param(
    [string]$Version = ""
)

$ErrorActionPreference = "Stop"

$RootDir = Split-Path -Parent $PSScriptRoot
$XmakeLua = Join-Path $RootDir "xmake.lua"

if ([string]::IsNullOrWhiteSpace($Version)) {
    if (-not (Test-Path $XmakeLua)) {
        throw "xmake.lua not found at $XmakeLua"
    }
    $xmakeContent = Get-Content -Raw $XmakeLua
    if ($xmakeContent -match 'set_version\("([^"]+)"\)') {
        $Version = $Matches[1]
    } else {
        throw "Could not parse set_version(...) from $XmakeLua"
    }
}

$SevenZip = "C:\Program Files\7-Zip\7z.exe"
if (-not (Test-Path $SevenZip)) {
    throw "7-Zip not found at $SevenZip"
}

$SeDllPath   = Join-Path $RootDir "build\release\se1597\NoHairClipBack.dll"
$AeDllPath   = Join-Path $RootDir "build\release\ae\NoHairClipBack.dll"
$IniPath     = Join-Path $RootDir "config\NoHairClipBack.ini"
$LicensePath = Join-Path $RootDir "LICENSE"
$LicenseTxt  = Join-Path $RootDir "LICENSE.txt"
$ExceptPath  = Join-Path $RootDir "EXCEPTIONS.md"
$ReadmeTxt   = Join-Path $RootDir "README.txt"
$ReadmeMd    = Join-Path $RootDir "README.md"
$McmConfig   = Join-Path $RootDir "mcm\MCM\Config\NoHairClipBack\config.json"
$McmSettings = Join-Path $RootDir "mcm\MCM\Config\NoHairClipBack\settings.ini"
$McmEsp      = Join-Path $RootDir "mcm\NoHairClipBack.esp"

foreach ($req in @($SeDllPath, $AeDllPath, $IniPath, $LicensePath, $LicenseTxt, $ExceptPath, $ReadmeTxt, $ReadmeMd, $McmConfig, $McmSettings, $McmEsp)) {
    if (-not (Test-Path $req)) {
        throw "Required file missing: $req"
    }
}

$FinalDir = Join-Path $RootDir "final"
if (-not (Test-Path $FinalDir)) {
    New-Item -ItemType Directory -Path $FinalDir | Out-Null
}

$ModName = "No Hair Clipping Backpacks (FSMP)"

$Targets = @(
    @{ Label = "SE 1.5.97";   Dll = $SeDllPath },
    @{ Label = "AE 1.6.1170"; Dll = $AeDllPath },
    @{ Label = "AE 1.7.104";  Dll = $AeDllPath }
)

$CreatedArchives = @()

foreach ($t in $Targets) {
    $label = $t.Label
    $dll   = $t.Dll
    $archivePath = Join-Path $FinalDir "$ModName v$Version - $label.7z"
    $stageDir    = Join-Path $RootDir ("build\pkg_" + ($label -replace '[^A-Za-z0-9]', '_'))

    if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
    if (Test-Path $archivePath) { Remove-Item -Force $archivePath }

    New-Item -ItemType Directory -Path (Join-Path $stageDir "SKSE\Plugins") | Out-Null
    New-Item -ItemType Directory -Path (Join-Path $stageDir "MCM\Config\NoHairClipBack") | Out-Null

    Copy-Item -Force $dll         (Join-Path $stageDir "SKSE\Plugins\NoHairClipBack.dll")
    Copy-Item -Force $IniPath     (Join-Path $stageDir "SKSE\Plugins\NoHairClipBack.ini")
    Copy-Item -Force $McmConfig   (Join-Path $stageDir "MCM\Config\NoHairClipBack\config.json")
    Copy-Item -Force $McmSettings (Join-Path $stageDir "MCM\Config\NoHairClipBack\settings.ini")
    Copy-Item -Force $McmEsp      (Join-Path $stageDir "NoHairClipBack.esp")
    Copy-Item -Force $LicensePath (Join-Path $stageDir "LICENSE")
    Copy-Item -Force $LicenseTxt  (Join-Path $stageDir "LICENSE.txt")
    Copy-Item -Force $ExceptPath  (Join-Path $stageDir "EXCEPTIONS.md")
    Copy-Item -Force $ReadmeTxt   (Join-Path $stageDir "README.txt")
    Copy-Item -Force $ReadmeMd    (Join-Path $stageDir "README.md")

    $packItems = @(
        "SKSE",
        "MCM",
        "NoHairClipBack.esp",
        "LICENSE",
        "LICENSE.txt",
        "EXCEPTIONS.md",
        "README.txt",
        "README.md"
    )

    Push-Location $stageDir
    try {
        & $SevenZip a -t7z -mx=9 $archivePath $packItems | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "7z failed creating $archivePath" }
    } finally {
        Pop-Location
    }

    Remove-Item -Recurse -Force $stageDir
    $CreatedArchives += $archivePath
}

# Clean Source ZIP
$SourceArchive = Join-Path $FinalDir "$ModName v$Version - Source.zip"
$StageSrc      = Join-Path $RootDir "build\pkg_source"
if (Test-Path $StageSrc) { Remove-Item -Recurse -Force $StageSrc }
if (Test-Path $SourceArchive) { Remove-Item -Force $SourceArchive }

New-Item -ItemType Directory -Path $StageSrc | Out-Null
Copy-Item -Recurse -Force (Join-Path $RootDir "src")     (Join-Path $StageSrc "src")
Copy-Item -Recurse -Force (Join-Path $RootDir "config")  (Join-Path $StageSrc "config")
Copy-Item -Recurse -Force (Join-Path $RootDir "mcm")     (Join-Path $StageSrc "mcm")
Copy-Item -Recurse -Force (Join-Path $RootDir "scripts") (Join-Path $StageSrc "scripts")
Copy-Item -Force $XmakeLua    (Join-Path $StageSrc "xmake.lua")
Copy-Item -Force $LicensePath (Join-Path $StageSrc "LICENSE")
Copy-Item -Force $LicenseTxt  (Join-Path $StageSrc "LICENSE.txt")
Copy-Item -Force $ExceptPath  (Join-Path $StageSrc "EXCEPTIONS.md")
Copy-Item -Force $ReadmeTxt   (Join-Path $StageSrc "README.txt")
Copy-Item -Force $ReadmeMd    (Join-Path $StageSrc "README.md")
Copy-Item -Force (Join-Path $RootDir "GEMINI.md") (Join-Path $StageSrc "GEMINI.md")

Push-Location $StageSrc
try {
    & $SevenZip a -tzip -mx=9 $SourceArchive "src" "config" "mcm" "scripts" "xmake.lua" "LICENSE" "LICENSE.txt" "EXCEPTIONS.md" "README.txt" "README.md" "GEMINI.md" | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "7z failed creating $SourceArchive" }
} finally {
    Pop-Location
}

Remove-Item -Recurse -Force $StageSrc
$CreatedArchives += $SourceArchive

Write-Host "`n=== Archive Verification ==="
foreach ($arc in $CreatedArchives) {
    & $SevenZip l $arc | Out-Host
}
