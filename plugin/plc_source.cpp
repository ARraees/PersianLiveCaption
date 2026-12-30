#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include <obs-module.h>

#include "plugin/plc_source.h"
#include "audio/audio_ring_buffer.h"
#include "audio/streaming_resampler.h"
#include "output/txt_file_writer.h"
#include "speech/tinyasr_recognizer.h"
#include "transcript/transcript.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace plc {
namespace {

constexpr const char* kAudioSourceKey = "audio_source";
constexpr const char* kTextSourceKey = "text_source";
constexpr const char* kTxtPathKey = "txt_path";
constexpr const char* kMaxWordsKey = "max_words";
constexpr const char* kAutoStartKey = "auto_start";

constexpr long long kDefaultMaxWords = 10;
constexpr long long kMaxWordsLimit = 500;  // upper bound for the UI spin box

constexpr const char* kAsrModelRelative = "models/en-fa.tzf";
constexpr const char* kVadModelRelative = "models/silero_vad.onnx";

constexpr size_t kChunkSamples16k = 1600;  // 100 ms at 16 kHz
constexpr size_t kMaxQueueSeconds = 2;     // bounded queue: about 2 s of audio

constexpr uint64_t kAutoStartTimeoutMs = 8000;
constexpr uint64_t kAutoStartRetryMs = 200;

struct Session;
struct PlcSource;

std::string tr(const char* key) {
    return std::string(obs_module_text(key));
}

uint64_t nowMs() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

std::string errorStatus(const std::string& message) {
    return tr("Status.ErrorPrefix") + ": " + message;
}

// ---------------------------------------------------------------------------
// UI-thread task dispatch (OBS_TASK_UI)
// ---------------------------------------------------------------------------

struct UiTask {
    std::function<void()> fn;
    obs_source_t* keep_alive = nullptr;
};

void runUiTask(void* param) {
    std::unique_ptr<UiTask> task(static_cast<UiTask*>(param));
    task->fn();
    if (task->keep_alive) obs_source_release(task->keep_alive);
}

// Takes ownership of source_ref (may be null), which is released on the UI thread
// after fn finishes. The reference keeps the object alive until then.
void postUiTaskOwned(obs_source_t* source_ref, std::function<void()> fn) {
    auto* task = new UiTask{std::move(fn), source_ref};
    obs_queue_task(OBS_TASK_UI, &runUiTask, task, false);
}

// Acquires a reference for the duration of the task. Returns silently if the
// keep_alive source is already being destroyed.
void postUiTask(obs_source_t* keep_alive, std::function<void()> fn) {
    if (!keep_alive) {
        postUiTaskOwned(nullptr, std::move(fn));
        return;
    }
    obs_source_t* ref = obs_source_get_ref(keep_alive);
    if (!ref) return;
    postUiTaskOwned(ref, std::move(fn));
}

// Writes text to an existing OBS text source without clobbering its other settings.
// Caller must be on the UI thread (or own a task on it).
void applyTextToSource(obs_source_t* text_source, const std::string& utf8_text) {
    if (!text_source) return;
    obs_data_t* settings = obs_data_create();
    if (!settings) return;
    obs_data_set_string(settings, "text", utf8_text.c_str());
    obs_source_update(text_source, settings);
    obs_data_release(settings);
}

// Queues a subtitle update on the UI thread, holding a reference to the text source.
void requestTextUpdate(obs_source_t* text_source, const std::string& utf8_text) {
    obs_source_t* ref = obs_source_get_ref(text_source);
    if (!ref) return;
    postUiTaskOwned(ref, [ref, utf8_text]() { applyTextToSource(ref, utf8_text); });
}

// ---------------------------------------------------------------------------
// Session state
// ---------------------------------------------------------------------------

struct Session {
    uint64_t id = 0;
    obs_source_t* audio_source = nullptr;  // owned reference
    obs_source_t* text_source = nullptr;   // owned reference
    uint32_t source_rate = 48000;
    uint32_t source_channels = 2;

    std::string asr_model_path;
    std::string vad_model_path;
    std::string txt_path;
    std::size_t max_display_words = static_cast<std::size_t>(kDefaultMaxWords);

    AudioRingBuffer ring;

    std::atomic<bool> stop_requested{false};
    std::mutex wake_mutex;
    std::condition_variable wake_cv;
    std::thread worker;

    ~Session() {
        if (worker.joinable()) worker.join();
        if (audio_source) obs_source_release(audio_source);
        if (text_source) obs_source_release(text_source);
    }
};

struct PlcSource {
    obs_source_t* source = nullptr;
    std::unique_ptr<Session> session;
    uint64_t next_session_id = 1;

    std::mutex status_mutex;
    std::string status;
    bool status_error = false;

    obs_hotkey_id hotkey_start = OBS_INVALID_HOTKEY_ID;
    obs_hotkey_id hotkey_stop = OBS_INVALID_HOTKEY_ID;

    // Auto-start retries briefly so the audio and subtitle sources have been
    // created by OBS's scene collection loader before the first attempt.
    std::atomic<bool> auto_start_pending{false};
    std::atomic<bool> auto_start_in_flight{false};
    std::atomic<uint64_t> auto_start_next_ms{0};
    uint64_t auto_start_deadline_ms = 0;
    std::atomic<bool> auto_start_tick_registered{false};

    // Reloading the properties view must happen after a button callback has
    // returned; the tick callback defers it to a fresh UI task.
    std::atomic<bool> reload_pending{false};
    std::atomic<bool> reload_tick_registered{false};
};

std::string statusText(PlcSource* self, bool& is_error) {
    if (!self) {
        is_error = false;
        return tr("Status.Stopped");
    }
    std::lock_guard<std::mutex> lock(self->status_mutex);
    is_error = self->status_error;
    return self->status.empty() ? tr("Status.Stopped") : self->status;
}

void setStatusLocal(PlcSource* self, const std::string& status, bool is_error) {
    std::lock_guard<std::mutex> lock(self->status_mutex);
    self->status = status;
    self->status_error = is_error;
}

void setStatusFromWorker(PlcSource* self, const std::string& status, bool is_error) {
    setStatusLocal(self, status, is_error);
    // Called from the worker thread: obs_queue_task() posts this to the UI
    // event loop, where reloading the properties is safe.
    postUiTask(self->source, [source = self->source]() {
        obs_source_update_properties(source);
    });
}

// Updates the already-created properties in place. Called from a property
// button callback on the UI thread: the callback returns true, and OBS then
// queues RefreshProperties itself after the callback returns. Calling
// obs_source_update_properties() (or obs_queue_task(OBS_TASK_UI), which runs
// inline on the UI thread) here would reload and delete the properties widgets
// while the clicked button's Qt slot is still on the stack.
void applyStatusToProperties(obs_properties_t* props, PlcSource* self) {
    if (!props) return;
    const bool running = self && self->session != nullptr;
    for (const char* key :
         {kAudioSourceKey, kTextSourceKey, "create_text_source", kMaxWordsKey, kTxtPathKey,
          kAutoStartKey}) {
        if (obs_property_t* p = obs_properties_get(props, key)) {
            obs_property_set_enabled(p, !running);
        }
    }
    if (obs_property_t* start_button = obs_properties_get(props, "start")) {
        obs_property_set_enabled(start_button, !running);
    }
    if (obs_property_t* stop_button = obs_properties_get(props, "stop")) {
        obs_property_set_enabled(stop_button, running);
    }
    if (obs_property_t* status_property = obs_properties_get(props, "status")) {
        bool is_error = false;
        const std::string status = statusText(self, is_error);
        obs_property_set_description(status_property, status.c_str());
        obs_property_text_set_info_type(
            status_property, is_error ? OBS_TEXT_INFO_ERROR : OBS_TEXT_INFO_NORMAL);
    }
}

// ---------------------------------------------------------------------------
// Audio capture callback (OBS audio thread)
// ---------------------------------------------------------------------------

void audioCaptureCallback(void* param, obs_source_t* /*source*/, const struct audio_data* data,
                          bool muted) {
    auto* session = static_cast<Session*>(param);
    if (!session || !data || data->frames == 0) return;

    const uint32_t frames = data->frames;
    const uint32_t channels = session->source_channels;
    if (channels == 0 || channels > MAX_AUDIO_CHANNELS) return;

    const float* planes[MAX_AUDIO_CHANNELS] = {};
    if (!muted) {
        for (uint32_t ch = 0; ch < channels; ++ch) {
            if (!data->data[ch]) return;
            planes[ch] = reinterpret_cast<const float*>(data->data[ch]);
        }
    }

    constexpr uint32_t kBlock = 1024;
    float mono[kBlock];
    const float inv_channels = 1.0f / static_cast<float>(channels);
    uint32_t offset = 0;
    while (offset < frames) {
        const uint32_t count = std::min<uint32_t>(kBlock, frames - offset);
        if (muted) {
            std::fill_n(mono, count, 0.0f);
        } else if (channels == 1) {
            std::memcpy(mono, planes[0] + offset, count * sizeof(float));
        } else {
            for (uint32_t i = 0; i < count; ++i) {
                float sum = 0.0f;
                for (uint32_t ch = 0; ch < channels; ++ch) {
                    sum += planes[ch][offset + i];
                }
                mono[i] = sum * inv_channels;
            }
        }
        session->ring.write(mono, count);
        offset += count;
    }
}

// ---------------------------------------------------------------------------
// Worker thread
// ---------------------------------------------------------------------------

void stopSession(PlcSource* self, const std::string& status_after, bool is_error);
long long readMaxWords(obs_data_t* settings);

void reportWorkerError(PlcSource* owner, Session* session, const std::string& message) {
    if (!owner || !session) return;
    blog(LOG_WARNING, "[PersianLiveCaption] %s", message.c_str());
    const std::string status = errorStatus(message);
    setStatusFromWorker(owner, status, true);

    const uint64_t session_id = session->id;
    const std::string msg_status = status;
    postUiTask(owner->source, [owner, session_id, msg_status]() {
        if (owner->session && owner->session->id == session_id) {
            stopSession(owner, msg_status, true);
        }
        // This task runs outside of any property widget callback, so a
        // properties refresh is safe here.
        if (owner->source) obs_source_update_properties(owner->source);
    });
}

void runWorker(Session* session, PlcSource* owner) {
    try {
        std::string error;

        TxtFileWriter writer;
        if (!writer.open(session->txt_path, false, error)) {
            reportWorkerError(owner, session, error);
            return;
        }

        TinyAsrRecognizer recognizer;
        if (!recognizer.loadModels(session->asr_model_path, session->vad_model_path, error)) {
            reportWorkerError(owner, session, tr("Error.ModelsLoad") + ": " + error);
            return;
        }
        if (!recognizer.start("fa", error)) {
            reportWorkerError(owner, session, tr("Error.StartRecognition") + ": " + error);
            return;
        }

        setStatusFromWorker(owner, tr("Status.Running"), false);

        StreamingResampler resampler;
        resampler.configure(session->source_rate, 16000);

        Transcript transcript;
        std::vector<float> ready;
        ready.reserve(kChunkSamples16k * 2);
        std::vector<float> drain(4096);

        auto applyUpdate = [&](const RecognitionUpdate& update) -> bool {
            const TranscriptDelta delta = transcript.apply(update);
            if (delta.committed_changed) {
                const bool ok = delta.replaced_all ? writer.rewrite(delta.committed_delta, error)
                                                   : writer.append(delta.committed_delta, error);
                if (!ok) return false;
            }
            if (delta.committed_changed || delta.partial_changed) {
                requestTextUpdate(session->text_source,
                                  transcript.displayTextLimited(session->max_display_words));
            }
            return true;
        };

        auto pushSamples = [&](const float* samples, size_t count) -> bool {
            RecognitionUpdate update;
            if (!recognizer.push(samples, count, update, error)) return false;
            return applyUpdate(update);
        };

        auto processAvailable = [&]() -> bool {
            for (;;) {
                const size_t count = session->ring.read(drain.data(), drain.size());
                if (count == 0) break;
                resampler.process(drain.data(), count, ready);

                size_t offset = 0;
                while (ready.size() - offset >= kChunkSamples16k) {
                    if (!pushSamples(ready.data() + offset, kChunkSamples16k)) return false;
                    offset += kChunkSamples16k;
                }
                if (offset > 0) {
                    const size_t remaining = ready.size() - offset;
                    if (remaining > 0) {
                        std::memmove(ready.data(), ready.data() + offset, remaining * sizeof(float));
                    }
                    ready.resize(remaining);
                }
            }
            return true;
        };

        bool fatal = false;
        while (!session->stop_requested.load(std::memory_order_acquire)) {
            if (session->audio_source && obs_source_removed(session->audio_source)) {
                error = tr("Error.AudioSourceRemoved");
                fatal = true;
                break;
            }
            if (session->text_source && obs_source_removed(session->text_source)) {
                error = tr("Error.TextSourceRemoved");
                fatal = true;
                break;
            }
            if (!processAvailable()) {
                fatal = true;
                break;
            }
            std::unique_lock<std::mutex> lock(session->wake_mutex);
            session->wake_cv.wait_for(lock, std::chrono::milliseconds(5), [session]() {
                return session->stop_requested.load(std::memory_order_acquire);
            });
        }

        if (!fatal) {
            // Drain everything that was captured before Stop was requested.
            if (!processAvailable()) fatal = true;
        }
        if (!fatal && !ready.empty()) {
            if (!pushSamples(ready.data(), ready.size())) fatal = true;
            ready.clear();
        }
        if (!fatal) {
            RecognitionUpdate final_update;
            if (!recognizer.finish(final_update, error)) fatal = true;
            else if (!applyUpdate(final_update)) fatal = true;
        }

        if (fatal) {
            reportWorkerError(owner, session,
                              error.empty() ? tr("Error.RecognitionFailed") : error);
        } else {
            recognizer.stop();
            const uint64_t dropped = session->ring.droppedSamples();
            if (dropped > 0) {
                blog(LOG_WARNING, "[PersianLiveCaption] audio queue overflow: dropped %llu samples",
                     static_cast<unsigned long long>(dropped));
            }
            blog(LOG_INFO, "[PersianLiveCaption] session stopped");
        }
        writer.close();
    } catch (const std::exception& e) {
        reportWorkerError(owner, session, tr("Error.WorkerException") + ": " + e.what());
    } catch (...) {
        reportWorkerError(owner, session, tr("Error.WorkerException"));
    }
}

// ---------------------------------------------------------------------------
// Start / stop (UI thread)
// ---------------------------------------------------------------------------

std::string defaultTxtPath() {
#ifdef _WIN32
    // Use the wide API so non-ASCII user profile directories survive as UTF-8.
    wchar_t buffer[32768];
    const DWORD length = GetEnvironmentVariableW(L"USERPROFILE", buffer, 32768);
    if (length > 0 && length < 32768) {
        const int needed = WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int>(length),
                                               nullptr, 0, nullptr, nullptr);
        if (needed > 0) {
            std::string base(static_cast<size_t>(needed), '\0');
            WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int>(length), base.data(),
                                needed, nullptr, nullptr);
            return base + "\\Documents\\PersianLiveCaption.txt";
        }
    }
    return "PersianLiveCaption.txt";
#else
    const char* profile = std::getenv("USERPROFILE");
    std::string base = (profile && *profile) ? std::string(profile) : std::string(".");
    return base + "/Documents/PersianLiveCaption.txt";
#endif
}

uint32_t speakerChannels(enum speaker_layout layout) {
    const uint32_t channels = get_audio_channels(layout);
    // OBS documents SPEAKERS_UNKNOWN fallback as stereo.
    return channels > 0 ? channels : 2u;
}

void stopSession(PlcSource* self, const std::string& status_after, bool is_error) {
    std::unique_ptr<Session> session = std::move(self->session);
    if (session) {
        if (session->audio_source) {
            obs_source_remove_audio_capture_callback(session->audio_source, &audioCaptureCallback,
                                                     session.get());
        }
        session->stop_requested.store(true, std::memory_order_release);
        session->wake_cv.notify_all();
        if (session->worker.joinable()) session->worker.join();
        session.reset();
    }
    setStatusLocal(self, status_after, is_error);
    // Do not call obs_source_update_properties() synchronously here: this
    // function runs inside the button callback when the user clicks Start/Stop,
    // and OBS would reload/delete the properties widgets while the clicked
    // button's Qt slot is still on the stack. Button callbacks return true, so
    // OBS queues the properties refresh itself after the callback returns.
}

bool startSession(PlcSource* self, std::string& error) {
    if (!self || !self->source) {
        error = tr("Error.SourceNotInitialized");
        return false;
    }
    if (self->session) {
        error = tr("Error.AlreadyRunning");
        return false;
    }

    obs_data_t* settings = obs_source_get_settings(self->source);
    if (!settings) {
        error = tr("Error.ReadSettings");
        return false;
    }
    const std::string audio_name = obs_data_get_string(settings, kAudioSourceKey);
    const std::string text_name = obs_data_get_string(settings, kTextSourceKey);
    const std::string txt_path = obs_data_get_string(settings, kTxtPathKey);
    const long long max_words = readMaxWords(settings);
    obs_data_release(settings);

    if (audio_name.empty()) {
        error = tr("Error.AudioSourceRequired");
        return false;
    }
    if (text_name.empty()) {
        error = tr("Error.TextSourceRequired");
        return false;
    }
    if (txt_path.empty()) {
        error = tr("Error.TxtPathRequired");
        return false;
    }

    obs_source_t* audio_source = obs_get_source_by_name(audio_name.c_str());
    if (!audio_source) {
        error = tr("Error.AudioSourceNotFound") + ": " + audio_name;
        return false;
    }
    if (audio_source == self->source) {
        obs_source_release(audio_source);
        error = tr("Error.SelfCapture");
        return false;
    }
    if ((obs_source_get_output_flags(audio_source) & OBS_SOURCE_AUDIO) == 0) {
        obs_source_release(audio_source);
        error = tr("Error.NotAudioSource") + ": " + audio_name;
        return false;
    }

    obs_source_t* text_source = obs_get_source_by_name(text_name.c_str());
    if (!text_source) {
        obs_source_release(audio_source);
        error = tr("Error.TextSourceNotFound") + ": " + text_name;
        return false;
    }
    const char* uid = obs_source_get_unversioned_id(text_source);
    if (!uid || std::strcmp(uid, "text_gdiplus") != 0) {
        obs_source_release(text_source);
        obs_source_release(audio_source);
        error = tr("Error.NotTextSource");
        return false;
    }

    obs_audio_info audio_info{};
    if (!obs_get_audio_info(&audio_info) || audio_info.samples_per_sec == 0) {
        obs_source_release(text_source);
        obs_source_release(audio_source);
        error = tr("Error.AudioNotInitialized");
        return false;
    }
    const uint32_t channels = speakerChannels(audio_info.speakers);
    if (channels == 0 || channels > MAX_AUDIO_CHANNELS) {
        obs_source_release(text_source);
        obs_source_release(audio_source);
        error = tr("Error.UnsupportedChannels");
        return false;
    }

    char* asr_file = obs_module_file(kAsrModelRelative);
    if (!asr_file) {
        obs_source_release(text_source);
        obs_source_release(audio_source);
        error = tr("Error.ModelNotFound") + ": " + kAsrModelRelative + " (" +
                tr("Error.ModelExpectedInData") + ")";
        return false;
    }
    const std::string asr_path = asr_file;
    bfree(asr_file);

    char* vad_file = obs_module_file(kVadModelRelative);
    if (!vad_file) {
        obs_source_release(text_source);
        obs_source_release(audio_source);
        error = tr("Error.ModelNotFound") + ": " + kVadModelRelative + " (" +
                tr("Error.ModelExpectedInData") + ")";
        return false;
    }
    const std::string vad_path = vad_file;
    bfree(vad_file);

    auto session = std::make_unique<Session>();
    session->id = self->next_session_id++;
    session->audio_source = audio_source;  // transfer reference
    session->text_source = text_source;    // transfer reference
    session->source_rate = audio_info.samples_per_sec;
    session->source_channels = channels;
    session->asr_model_path = asr_path;
    session->vad_model_path = vad_path;
    session->txt_path = txt_path;
    session->max_display_words = static_cast<std::size_t>(max_words);
    session->ring.reset(static_cast<size_t>(audio_info.samples_per_sec) * kMaxQueueSeconds);

    // Clear the subtitle source for the new session (we are on the UI thread).
    obs_data_t* clear_settings = obs_data_create();
    if (clear_settings) {
        obs_data_set_string(clear_settings, "text", "");
        obs_source_update(session->text_source, clear_settings);
        obs_data_release(clear_settings);
    }

    // Set the status before the worker starts so its later updates ("Running",
    // or a load error) cannot be overwritten by this thread.
    setStatusLocal(self, tr("Status.Starting"), false);

    obs_source_add_audio_capture_callback(session->audio_source, &audioCaptureCallback,
                                          session.get());
    try {
        session->worker = std::thread(runWorker, session.get(), self);
    } catch (const std::exception& e) {
        obs_source_remove_audio_capture_callback(session->audio_source, &audioCaptureCallback,
                                                 session.get());
        error = tr("Error.WorkerStart") + ": " + e.what();
        return false;
    }

    self->session = std::move(session);
    return true;
}

// ---------------------------------------------------------------------------
// OBS source callbacks
// ---------------------------------------------------------------------------

const char* sourceName(void* /*type_data*/) {
    return obs_module_text("Source.Name");
}

long long readMaxWords(obs_data_t* settings) {
    // Set the default on the settings object so old scene collections that do
    // not yet contain max_words pick up the default instead of 0 (unlimited).
    obs_data_set_default_int(settings, kMaxWordsKey, kDefaultMaxWords);
    long long value = obs_data_get_int(settings, kMaxWordsKey);
    if (value < 0) value = 0;
    if (value > kMaxWordsLimit) value = kMaxWordsLimit;
    return value;
}

void sourceDefaults(obs_data_t* settings) {
    obs_data_set_default_string(settings, kAudioSourceKey, "");
    obs_data_set_default_string(settings, kTextSourceKey, "");
    obs_data_set_default_int(settings, kMaxWordsKey, kDefaultMaxWords);
    obs_data_set_default_bool(settings, kAutoStartKey, false);
    const std::string path = defaultTxtPath();
    obs_data_set_default_string(settings, kTxtPathKey, path.c_str());
}

bool onStartClicked(obs_properties_t* props, obs_property_t* /*property*/, void* data) {
    auto* self = static_cast<PlcSource*>(data);
    if (!self) return false;
    if (self->session) {
        setStatusLocal(self, tr("Status.AlreadyRunning"), false);
        applyStatusToProperties(props, self);
        return true;
    }
    std::string error;
    if (!startSession(self, error)) {
        blog(LOG_WARNING, "[PersianLiveCaption] cannot start: %s", error.c_str());
        setStatusLocal(self, errorStatus(error), true);
    }
    applyStatusToProperties(props, self);
    return true;
}

bool onStopClicked(obs_properties_t* props, obs_property_t* /*property*/, void* data) {
    auto* self = static_cast<PlcSource*>(data);
    if (!self) return false;
    if (!self->session) {
        setStatusLocal(self, tr("Status.NotRunning"), false);
        applyStatusToProperties(props, self);
        return true;
    }
    stopSession(self, tr("Status.Stopped"), false);
    applyStatusToProperties(props, self);
    return true;
}

struct SourceEnumContext {
    std::vector<std::string> names;
    obs_source_t* self = nullptr;
    bool want_audio = false;
};

bool enumSourcesProc(void* param, obs_source_t* source) {
    auto* ctx = static_cast<SourceEnumContext*>(param);
    if (!ctx || !source || source == ctx->self) return true;
    const char* name = obs_source_get_name(source);
    if (!name || !*name) return true;

    const char* uid = obs_source_get_unversioned_id(source);
    if (ctx->want_audio) {
        const uint32_t flags = obs_source_get_output_flags(source);
        if ((flags & OBS_SOURCE_AUDIO) == 0) return true;
    } else {
        if (!uid) return true;
        const bool is_text = std::strcmp(uid, "text_gdiplus") == 0;
        if (!is_text) return true;
    }

    ctx->names.emplace_back(name);
    return true;
}

void addSourceList(obs_properties_t* props, const char* key, const char* label, bool audio,
                   obs_source_t* self) {
    obs_property_t* list =
        obs_properties_add_list(props, key, label, OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    SourceEnumContext ctx;
    ctx.self = self;
    ctx.want_audio = audio;
    obs_enum_sources(&enumSourcesProc, &ctx);
    std::sort(ctx.names.begin(), ctx.names.end());
    ctx.names.erase(std::unique(ctx.names.begin(), ctx.names.end()), ctx.names.end());
    for (const std::string& name : ctx.names) {
        obs_property_list_add_string(list, name.c_str(), name.c_str());
    }
}

void deferredReloadTick(void* param, float seconds);
bool onCreateSubtitleClicked(obs_properties_t* props, obs_property_t* property, void* data);

obs_properties_t* sourceProperties(void* data) {
    auto* self = static_cast<PlcSource*>(data);
    obs_properties_t* props = obs_properties_create();

    obs_properties_t* audio_group = obs_properties_create();
    addSourceList(audio_group, kAudioSourceKey, obs_module_text("Prop.AudioSource"), true,
                  self ? self->source : nullptr);
    obs_properties_add_bool(audio_group, kAutoStartKey, obs_module_text("Prop.AutoStart"));
    obs_properties_add_group(props, "group_audio", obs_module_text("Group.Audio"),
                             OBS_GROUP_NORMAL, audio_group);

    obs_properties_t* subtitle_group = obs_properties_create();
    addSourceList(subtitle_group, kTextSourceKey, obs_module_text("Prop.TextSource"), false,
                  self ? self->source : nullptr);
    obs_property_t* create_button = obs_properties_add_button2(
        subtitle_group, "create_text_source", obs_module_text("Prop.CreateTextSource"),
        &onCreateSubtitleClicked, self);
    if (create_button) {
        obs_property_set_long_description(
            create_button, obs_module_text("Prop.CreateTextSource.LongDesc"));
    }

    obs_data_t* settings = self && self->source ? obs_source_get_settings(self->source) : nullptr;
    if (settings) readMaxWords(settings);
    obs_property_t* max_words = obs_properties_add_int(
        subtitle_group, kMaxWordsKey, obs_module_text("Prop.MaxWords"), 0,
        static_cast<int>(kMaxWordsLimit), 1);
    if (max_words) {
        obs_property_set_long_description(max_words, obs_module_text("Prop.MaxWords.LongDesc"));
    }
    obs_properties_add_group(props, "group_subtitle", obs_module_text("Group.Subtitle"),
                             OBS_GROUP_NORMAL, subtitle_group);

    obs_properties_t* output_group = obs_properties_create();
    const char* current_path = settings ? obs_data_get_string(settings, kTxtPathKey) : "";
    const std::string default_path = defaultTxtPath();
    obs_properties_add_path(output_group, kTxtPathKey, obs_module_text("Prop.TxtPath"),
                            OBS_PATH_FILE_SAVE, obs_module_text("Prop.TxtFilter"),
                            (current_path && *current_path) ? current_path : default_path.c_str());
    obs_properties_add_group(props, "group_output", obs_module_text("Group.Output"),
                             OBS_GROUP_NORMAL, output_group);
    if (settings) obs_data_release(settings);

    obs_properties_t* controls_group = obs_properties_create();
    bool is_error = false;
    const std::string status = statusText(self, is_error);
    obs_property_t* status_property =
        obs_properties_add_text(controls_group, "status", status.c_str(), OBS_TEXT_INFO);
    if (status_property) {
        obs_property_text_set_info_type(status_property,
                                        is_error ? OBS_TEXT_INFO_ERROR : OBS_TEXT_INFO_NORMAL);
    }
    obs_properties_add_button2(controls_group, "start", obs_module_text("Prop.Start"),
                               &onStartClicked, self);
    obs_properties_add_button2(controls_group, "stop", obs_module_text("Prop.Stop"),
                               &onStopClicked, self);
    obs_properties_add_group(props, "group_controls", obs_module_text("Group.Controls"),
                             OBS_GROUP_NORMAL, controls_group);

    applyStatusToProperties(props, self);
    return props;
}

// ---------------------------------------------------------------------------
// Subtitle source creation, hotkeys and auto-start
// ---------------------------------------------------------------------------

std::string uniqueSourceName(const std::string& base) {
    for (int i = 1; i < 10000; ++i) {
        const std::string candidate = (i == 1) ? base : base + " " + std::to_string(i);
        obs_source_t* existing = obs_get_source_by_name(candidate.c_str());
        if (!existing) return candidate;
        obs_source_release(existing);
    }
    return base;
}

bool createSubtitleSource(PlcSource* self, std::string& created_name, std::string& error) {
    if (!self || !self->source) {
        error = tr("Error.SourceNotInitialized");
        return false;
    }

    HMODULE frontend = GetModuleHandleW(L"obs-frontend-api.dll");
    if (!frontend) {
        error = tr("Error.NoCurrentScene");
        return false;
    }
    using GetCurrentSceneFn = obs_source_t* (*)();
    GetCurrentSceneFn get_current_scene = nullptr;
    FARPROC proc = GetProcAddress(frontend, "obs_frontend_get_current_scene");
    static_assert(sizeof(get_current_scene) == sizeof(proc));
    std::memcpy(&get_current_scene, &proc, sizeof(get_current_scene));
    if (!get_current_scene) {
        error = tr("Error.NoCurrentScene");
        return false;
    }

    obs_source_t* scene_source = get_current_scene();
    obs_scene_t* scene = scene_source ? obs_scene_from_source(scene_source) : nullptr;
    if (!scene) {
        if (scene_source) obs_source_release(scene_source);
        error = tr("Error.NoCurrentScene");
        return false;
    }

    const std::string name = uniqueSourceName(tr("Created.SourceName"));
    obs_data_t* text_settings = obs_data_create();
    obs_data_set_string(text_settings, "text", "");
    obs_data_set_string(text_settings, "align", "center");
    const char* type_id = obs_get_latest_input_type_id("text_gdiplus");
    if (!type_id) type_id = "text_gdiplus";
    obs_source_t* text_source = obs_source_create(type_id, name.c_str(), text_settings, nullptr);
    obs_data_release(text_settings);
    if (!text_source) {
        obs_source_release(scene_source);
        error = tr("Error.CreateSubtitleSource");
        return false;
    }

    const bool added = obs_scene_add(scene, text_source) != nullptr;
    obs_source_release(scene_source);
    if (!added) {
        obs_source_release(text_source);
        error = tr("Error.CreateSubtitleSource");
        return false;
    }

    obs_data_t* patch = obs_data_create();
    obs_data_set_string(patch, kTextSourceKey, name.c_str());
    obs_source_update(self->source, patch);
    obs_data_release(patch);
    obs_source_release(text_source);

    created_name = name;
    return true;
}

// Rebuilds the property list (not just its widgets) so a newly created
// subtitle source appears and is selected in the source combo. OBS only
// schedules RefreshProperties after a button callback, which would keep the
// old item list and write the previous combo selection back to the settings.
void schedulePropertiesReload(PlcSource* self) {
    if (!self) return;
    self->reload_pending.store(true, std::memory_order_release);
    if (!self->reload_tick_registered.exchange(true, std::memory_order_acq_rel)) {
        obs_add_tick_callback(&deferredReloadTick, self);
    }
}

void deferredReloadTick(void* param, float /*seconds*/) {
    auto* self = static_cast<PlcSource*>(param);
    if (!self || !self->reload_pending.exchange(false, std::memory_order_acq_rel)) return;
    postUiTask(self->source, [self]() {
        if (self->reload_tick_registered.exchange(false, std::memory_order_acq_rel)) {
            obs_remove_tick_callback(&deferredReloadTick, self);
        }
        if (self->source) obs_source_update_properties(self->source);
    });
}

bool onCreateSubtitleClicked(obs_properties_t* props, obs_property_t* /*property*/, void* data) {
    auto* self = static_cast<PlcSource*>(data);
    if (!self) return false;
    std::string created_name;
    std::string error;
    if (!createSubtitleSource(self, created_name, error)) {
        blog(LOG_WARNING, "[PersianLiveCaption] cannot create subtitle source: %s", error.c_str());
        setStatusLocal(self, errorStatus(error), true);
        applyStatusToProperties(props, self);
        return false;
    }
    blog(LOG_INFO, "[PersianLiveCaption] created subtitle source '%s'", created_name.c_str());
    setStatusLocal(self, tr("Status.Stopped"), false);
    applyStatusToProperties(props, self);
    schedulePropertiesReload(self);
    return false;
}

void onHotkeyStart(void* data, obs_hotkey_id, obs_hotkey_t*, bool pressed) {
    if (!pressed) return;
    auto* self = static_cast<PlcSource*>(data);
    if (!self || !self->source) return;
    obs_source_t* keep = obs_source_get_ref(self->source);
    if (!keep) return;
    postUiTaskOwned(keep, [self]() {
        if (!self->session) {
            std::string error;
            if (!startSession(self, error)) {
                blog(LOG_WARNING, "[PersianLiveCaption] hotkey start failed: %s",
                     error.c_str());
                setStatusLocal(self, errorStatus(error), true);
            }
        }
        if (self->source) obs_source_update_properties(self->source);
    });
}

void onHotkeyStop(void* data, obs_hotkey_id, obs_hotkey_t*, bool pressed) {
    if (!pressed) return;
    auto* self = static_cast<PlcSource*>(data);
    if (!self || !self->source) return;
    obs_source_t* keep = obs_source_get_ref(self->source);
    if (!keep) return;
    postUiTaskOwned(keep, [self]() {
        if (self->session) {
            stopSession(self, tr("Status.Stopped"), false);
        } else {
            setStatusLocal(self, tr("Status.NotRunning"), false);
        }
        if (self->source) obs_source_update_properties(self->source);
    });
}

void autoStartTick(void* param, float /*seconds*/);

void finishAutoStart(PlcSource* self) {
    self->auto_start_pending.store(false, std::memory_order_release);
    self->auto_start_in_flight.store(false, std::memory_order_release);
    if (self->auto_start_tick_registered.exchange(false, std::memory_order_acq_rel)) {
        obs_remove_tick_callback(&autoStartTick, self);
    }
}

void autoStartTick(void* param, float /*seconds*/) {
    auto* self = static_cast<PlcSource*>(param);
    if (!self || !self->auto_start_pending.load(std::memory_order_acquire)) return;
    if (nowMs() < self->auto_start_next_ms.load(std::memory_order_relaxed)) return;
    if (self->auto_start_in_flight.exchange(true, std::memory_order_acq_rel)) return;

    postUiTask(self->source, [self]() {
        self->auto_start_in_flight.store(false, std::memory_order_release);
        if (!self->auto_start_pending.load(std::memory_order_acquire)) return;
        if (self->session) {
            finishAutoStart(self);
            return;
        }
        std::string error;
        if (startSession(self, error)) {
            finishAutoStart(self);
            blog(LOG_INFO, "[PersianLiveCaption] auto-started recognition");
            if (self->source) obs_source_update_properties(self->source);
            return;
        }
        const uint64_t now = nowMs();
        if (now >= self->auto_start_deadline_ms) {
            finishAutoStart(self);
            setStatusLocal(self, errorStatus(tr("Error.AutoStartFailed") + ": " + error), true);
            blog(LOG_WARNING, "[PersianLiveCaption] auto-start failed: %s", error.c_str());
            if (self->source) obs_source_update_properties(self->source);
        } else {
            self->auto_start_next_ms.store(now + kAutoStartRetryMs, std::memory_order_relaxed);
        }
    });
}

void beginAutoStart(PlcSource* self) {
    const uint64_t now = nowMs();
    self->auto_start_deadline_ms = now + kAutoStartTimeoutMs;
    self->auto_start_next_ms.store(now, std::memory_order_relaxed);
    self->auto_start_pending.store(true, std::memory_order_release);
    if (!self->auto_start_tick_registered.exchange(true, std::memory_order_acq_rel)) {
        obs_add_tick_callback(&autoStartTick, self);
    }
}

void* sourceCreate(obs_data_t* settings, obs_source_t* source) {
    auto* self = new PlcSource();
    self->source = source;
    self->status = tr("Status.Stopped");
    self->hotkey_start = obs_hotkey_register_source(
        source, "PersianLiveCaption.Start", obs_module_text("Hotkey.Start"), &onHotkeyStart, self);
    self->hotkey_stop = obs_hotkey_register_source(
        source, "PersianLiveCaption.Stop", obs_module_text("Hotkey.Stop"), &onHotkeyStop, self);

    if (settings && obs_data_get_bool(settings, kAutoStartKey)) {
        beginAutoStart(self);
    }
    return self;
}

void sourceDestroy(void* data) {
    auto* self = static_cast<PlcSource*>(data);
    if (!self) return;
    // Stop any pending auto-start and unregister callbacks before freeing self.
    self->auto_start_pending.store(false, std::memory_order_release);
    if (self->auto_start_tick_registered.exchange(false, std::memory_order_acq_rel)) {
        obs_remove_tick_callback(&autoStartTick, self);
    }
    self->reload_pending.store(false, std::memory_order_release);
    if (self->reload_tick_registered.exchange(false, std::memory_order_acq_rel)) {
        obs_remove_tick_callback(&deferredReloadTick, self);
    }
    if (self->hotkey_start != OBS_INVALID_HOTKEY_ID) {
        obs_hotkey_unregister(self->hotkey_start);
        self->hotkey_start = OBS_INVALID_HOTKEY_ID;
    }
    if (self->hotkey_stop != OBS_INVALID_HOTKEY_ID) {
        obs_hotkey_unregister(self->hotkey_stop);
        self->hotkey_stop = OBS_INVALID_HOTKEY_ID;
    }
    // Stopping on the UI/destroy thread: detach, flush, join, release.
    stopSession(self, tr("Status.Stopped"), false);
    delete self;
}

}  // namespace

const obs_source_info* sourceInfo() {
    static const obs_source_info info = []() {
        obs_source_info si{};
        si.id = "persian_live_caption";
        si.type = OBS_SOURCE_TYPE_INPUT;
        si.output_flags = 0;
        si.get_name = &sourceName;
        si.create = &sourceCreate;
        si.destroy = &sourceDestroy;
        si.get_defaults = &sourceDefaults;
        si.get_properties = &sourceProperties;
        si.icon_type = OBS_ICON_TYPE_TEXT;
        return si;
    }();
    return &info;
}

}  // namespace plc
