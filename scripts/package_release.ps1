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
$FomodInfo   = Join-Path $RootDir "fomod\info.xml"
$FomodConfig = Join-Path $RootDir "fomod\ModuleConfig.xml"
$McmConfig   = Join-Path $RootDir "mcm\MCM\Config\NoHairClipBack\config.json"
$McmSettings = Join-Path $RootDir "mcm\MCM\Config\NoHairClipBack\settings.ini"
$McmEsp      = Join-Path $RootDir "mcm\NoHairClipBack.esp"

foreach ($req in @($SeDllPath, $AeDllPath, $IniPath, $LicensePath, $LicenseTxt, $ExceptPath, $ReadmeTxt, $ReadmeMd, $FomodInfo, $FomodConfig, $McmConfig, $McmSettings, $McmEsp)) {
    if (-not (Test-Path $req)) {
        throw "Required file missing: $req"
    }
}

$FinalDir = Join-Path $RootDir "final"
if (-not (Test-Path $FinalDir)) {
    New-Item -ItemType Directory -Path $FinalDir | Out-Null
}

function Write-IniWithSMF {
    param(
        [string]$BaseContent,
        [string]$DestPath,
        [string]$EnableSMFMenu
    )
    $updated = $BaseContent -replace '(?m)^bEnableSMFMenu\s*=.*$', "bEnableSMFMenu = $EnableSMFMenu"
    Set-Content -Path $DestPath -Value $updated -Encoding UTF8 -NoNewline
}

$baseIniContent = Get-Content -Raw $IniPath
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

    $dirs = @(
        "fomod",
        "00 Core\SKSE\Plugins",
        "01 Menu - None\SKSE\Plugins",
        "02 Menu - SMF\SKSE\Plugins",
        "03 Menu - MCM\SKSE\Plugins",
        "03 Menu - MCM\MCM\Config\NoHairClipBack"
    )
    foreach ($d in $dirs) {
        New-Item -ItemType Directory -Path (Join-Path $stageDir $d) | Out-Null
    }

    $infoXml = (Get-Content -Raw $FomodInfo) -replace '<Name>No Hair Clipping Backpacks \(FSMP\)</Name>', "<Name>No Hair Clipping Backpacks (FSMP) ($label)</Name>"
    Set-Content -Path (Join-Path $stageDir "fomod\info.xml") -Value $infoXml -Encoding UTF8 -NoNewline
    Copy-Item -Force $FomodConfig (Join-Path $stageDir "fomod\ModuleConfig.xml")
    Copy-Item -Force $LicensePath (Join-Path $stageDir "LICENSE")
    Copy-Item -Force $LicenseTxt  (Join-Path $stageDir "LICENSE.txt")
    Copy-Item -Force $ExceptPath  (Join-Path $stageDir "EXCEPTIONS.md")
    Copy-Item -Force $ReadmeTxt   (Join-Path $stageDir "README.txt")
    Copy-Item -Force $ReadmeMd    (Join-Path $stageDir "README.md")

    Copy-Item -Force $dll (Join-Path $stageDir "00 Core\SKSE\Plugins\NoHairClipBack.dll")

    Write-IniWithSMF -BaseContent $baseIniContent -DestPath (Join-Path $stageDir "01 Menu - None\SKSE\Plugins\NoHairClipBack.ini") -EnableSMFMenu "false"
    Write-IniWithSMF -BaseContent $baseIniContent -DestPath (Join-Path $stageDir "02 Menu - SMF\SKSE\Plugins\NoHairClipBack.ini")  -EnableSMFMenu "true"
    Write-IniWithSMF -BaseContent $baseIniContent -DestPath (Join-Path $stageDir "03 Menu - MCM\SKSE\Plugins\NoHairClipBack.ini")  -EnableSMFMenu "false"

    Copy-Item -Force $McmEsp      (Join-Path $stageDir "03 Menu - MCM\NoHairClipBack.esp")
    Copy-Item -Force $McmConfig   (Join-Path $stageDir "03 Menu - MCM\MCM\Config\NoHairClipBack\config.json")
    Copy-Item -Force $McmSettings (Join-Path $stageDir "03 Menu - MCM\MCM\Config\NoHairClipBack\settings.ini")

    $packItems = @(
        "fomod",
        "00 Core",
        "01 Menu - None",
        "02 Menu - SMF",
        "03 Menu - MCM",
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
Copy-Item -Recurse -Force (Join-Path $RootDir "fomod")   (Join-Path $StageSrc "fomod")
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
    & $SevenZip a -tzip -mx=9 $SourceArchive "src" "config" "fomod" "mcm" "scripts" "xmake.lua" "LICENSE" "LICENSE.txt" "EXCEPTIONS.md" "README.txt" "README.md" "GEMINI.md" | Out-Host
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
