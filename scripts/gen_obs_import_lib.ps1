param(
    [Parameter(Mandatory = $true)][string]$ObsDll,
    [Parameter(Mandatory = $true)][string]$Dumpbin,
    [Parameter(Mandatory = $true)][string]$LibExe,
    [Parameter(Mandatory = $true)][string]$OutDef,
    [Parameter(Mandatory = $true)][string]$OutLib
)

$ErrorActionPreference = "Stop"
$defDir = Split-Path -Parent $OutDef
$libDir = Split-Path -Parent $OutLib
if ($defDir) { New-Item -ItemType Directory -Force -Path $defDir | Out-Null }
if ($libDir) { New-Item -ItemType Directory -Force -Path $libDir | Out-Null }

$exports = & $Dumpbin /nologo /exports $ObsDll
if ($LASTEXITCODE -ne 0) {
    throw "dumpbin failed with exit code $LASTEXITCODE"
}

$names = New-Object System.Collections.Generic.List[string]
foreach ($line in $exports) {
    if ($line -match '^\s*\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+(\S+)') {
        $name = $matches[1]
        if ($name -ne "name" -and -not $names.Contains($name)) {
            $names.Add($name)
        }
    }
}
if ($names.Count -eq 0) {
    throw "No exports found in $ObsDll"
}

$lines = New-Object System.Collections.Generic.List[string]
$lines.Add("LIBRARY obs.dll")
$lines.Add("EXPORTS")
foreach ($name in $names) {
    $lines.Add("    $name")
}
[System.IO.File]::WriteAllLines($OutDef, $lines, [System.Text.Encoding]::ASCII)

& $LibExe /nologo /machine:x64 "/def:$OutDef" "/out:$OutLib"
if ($LASTEXITCODE -ne 0) {
    throw "lib.exe failed with exit code $LASTEXITCODE"
}
