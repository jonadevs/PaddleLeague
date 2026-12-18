<#
.SYNOPSIS
    Builds, cooks, stages and archives Paddle League for Windows 64-bit.

.DESCRIPTION
    Runs Unreal's RunUAT BuildCookRun with the project's packaging settings (pak files,
    IoStore, compression and prerequisites from Config/DefaultGame.ini). The finished game
    goes to <OutputDir>\<Configuration>\PaddleLeague.exe, by default
    Build\Windows\Shipping\PaddleLeague.exe. A previous build of the same configuration is
    replaced only after the new one has been archived and checked.

    Run it from any folder with Windows PowerShell 5.1 or PowerShell 7. Close any editor
    using this checkout. Other worktrees can keep their editor sessions open.

.EXAMPLE
    .\Tools\PackageWindows.ps1
    Packages a Shipping build into Build\Windows\Shipping.

.EXAMPLE
    .\Tools\PackageWindows.ps1 -Configuration Development -Shortcut -Zip
    Packages a Development build, adds a desktop shortcut and writes a zip next to it.
.EXAMPLE
    .\Tools\PackageWindows.ps1 -Friends
    Creates a private Shipping build and ZIP with the approved untrusted EOS game client.
#>
[CmdletBinding()]
param(
    # Shipping is the release configuration. Development keeps logging, the console and the
    # automation tests, so it can run the test suite from cooked content.
    [ValidateSet('Shipping', 'Development')]
    [string]$Configuration = 'Shipping',

    # The Unreal Engine install, either its root (...\UE_5.9) or its Engine folder.
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9'),

    # Where packaged builds go. Each configuration gets its own subfolder.
    [string]$OutputDir,

    # Rebuild the game and cook all content from scratch instead of incrementally.
    [switch]$Clean,

    # Also write <OutputDir>\PaddleLeague-<version>-Win64-<Configuration>.zip.
    [switch]$Zip,

    # Explicitly include a recoverable, untrusted game client in a separate private ZIP.
    [switch]$Friends,

    # Create or update a desktop shortcut to the packaged game.
    [switch]$Shortcut,

    # Keep Saved\StagedBuilds after archiving. By default it is removed to save disk space.
    [switch]$KeepStaging,

    # Reserve two consecutive listener ports for material generation and cooking in a worktree.
    [ValidateRange(1024,65534)]
    [int]$ModelContextProtocolPort = 19998,

    # Refuse to start with less free space than this on the project or output drive.
    [int]$MinFreeGB = 15
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = Split-Path -Parent $PSScriptRoot
$project = Join-Path $root 'PaddleLeague.uproject'
if (-not $OutputDir) { $OutputDir = Join-Path $root 'Build\Windows' }
$OutputDir = [IO.Path]::GetFullPath($OutputDir)
$privateDir = Join-Path $root 'Content\PrivatePlaytest'
$clientFile = Join-Path $privateDir 'PaddleFriends.cfg'
if (Test-Path -LiteralPath $privateDir) {
    throw "Reserved packaging folder already exists. Check for an interrupted private build at $privateDir."
}
$edition = $Configuration
if ($Friends) {
    if ($Configuration -ne 'Shipping') { throw 'Friends builds require Shipping.' }
    $edition = 'Friends'
    $Zip = $true
    . (Join-Path $PSScriptRoot 'Packaging\Friends.ps1')
    $profileFile = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'PaddleLeague\Online\PaddleOnline.ini'
    $friendsSettings = Read-FriendsSettings $profileFile
}
$final = Join-Path $OutputDir $edition
$runId = [guid]::NewGuid().ToString('N')
$archive = Join-Path $OutputDir ".$edition-incoming-$runId"
$stageRoot = Join-Path $root 'Saved\StagedBuilds'
$staging = Join-Path $stageRoot $runId
$logDir = Join-Path $root 'Saved\Logs'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$log = Join-Path $logDir "Package-$Configuration-$stamp.log"
$started = Get-Date

function Write-Step([string]$Text) {
    $elapsed = (Get-Date) - $started
    Write-Host ('[{0:hh\:mm\:ss}] {1}' -f $elapsed, $Text)
}

function Stop-Package([string]$Text) {
    Write-Host ''
    Write-Host "Packaging failed: $Text" -ForegroundColor Red
    if (Test-Path -LiteralPath $log) { Write-Host "Log: $log" }
    exit 1
}

function Get-FreeGB([string]$Path) {
    $drive = [IO.Path]::GetPathRoot($Path)
    return [math]::Round((New-Object IO.DriveInfo $drive).AvailableFreeSpace / 1GB, 1)
}

# Only operate on a direct child of the selected output or staging directory.
function Assert-PackageFolder([string]$ParentDir, [string]$Path) {
    $parentPath = (Get-Item -LiteralPath $ParentDir -Force).FullName.TrimEnd('\')
    $item = Get-Item -LiteralPath $Path -Force
    if (!$item.PSIsContainer -or $item.Parent.FullName.TrimEnd('\') -ne $parentPath -or
        ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        (Get-ChildItem -LiteralPath $Path -Recurse -Force -Attributes ReparsePoint | Select-Object -First 1)) {
        throw "Unsafe package directory: $Path"
    }
}

function Assert-PreviousBuild {
    if (!(Test-Path -LiteralPath $final)) { return }
    Assert-PackageFolder $OutputDir $final
    foreach ($file in @('PaddleLeague.exe', 'PaddleLeague\Content\Paks\PaddleLeague-Windows.utoc', 'Manifest_UFSFiles_Win64.txt')) {
        if (!(Test-Path -LiteralPath (Join-Path $final $file) -PathType Leaf)) {
            throw "Refusing to replace an unrecognized folder at $final. Choose another -OutputDir."
        }
    }
}

# ---------------------------------------------------------------- prerequisites
Assert-PreviousBuild
Write-Step "Paddle League Win64 $Configuration package"

if (-not (Test-Path -LiteralPath $project)) { Stop-Package "Project file not found at $project." }

$engineDir = $Engine
if (Test-Path -LiteralPath (Join-Path $Engine 'Engine\Build\BatchFiles\RunUAT.bat')) {
    $engineDir = Join-Path $Engine 'Engine'
}
$runUat = Join-Path $engineDir 'Build\BatchFiles\RunUAT.bat'
if (-not (Test-Path -LiteralPath $runUat)) {
    Stop-Package "RunUAT.bat not found under '$Engine'. Pass -Engine with the Unreal Engine 5.9 folder."
}

$versionFile = Join-Path $engineDir 'Build\Build.version'
$association = (Get-Content -LiteralPath $project -Raw | ConvertFrom-Json).EngineAssociation
if (Test-Path -LiteralPath $versionFile) {
    $version = Get-Content -LiteralPath $versionFile -Raw | ConvertFrom-Json
    $engineVersion = "$($version.MajorVersion).$($version.MinorVersion)"
    if ($association -and $engineVersion -ne $association) {
        Stop-Package "The engine at '$engineDir' is $engineVersion, but the project uses $association."
    }
    Write-Step "Engine $engineVersion.$($version.PatchVersion) (changelist $($version.Changelist)) at $engineDir"
}

# The editor module is rebuilt for the cook, which fails while an editor has it loaded.
$editors = @(Get-CimInstance Win32_Process -Filter "Name LIKE 'UnrealEditor%'" -ErrorAction SilentlyContinue |
    Where-Object { $_.CommandLine -and $_.CommandLine.Replace('/','\').IndexOf($project, [StringComparison]::OrdinalIgnoreCase) -ge 0 })
if ($editors.Count -gt 0) {
    Stop-Package "Unreal Editor is running with this project (process $($editors[0].ProcessId)). Close it and run the script again."
}
$running = @(Get-Process -Name 'PaddleLeague*' -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path.StartsWith($final, [StringComparison]::OrdinalIgnoreCase) })
if ($running.Count -gt 0) {
    Stop-Package "The packaged game in '$final' is still running. Close it first."
}

# Content binaries come from Git LFS. An LFS pointer file would cook as a broken package.
$pointers = @(Get-ChildItem -LiteralPath (Join-Path $root 'Content') -Recurse -File -Include *.uasset, *.umap -ErrorAction SilentlyContinue |
    Where-Object {
        $stream = [IO.File]::OpenRead($_.FullName)
        try {
            $buffer = New-Object byte[] 24
            $read = $stream.Read($buffer, 0, $buffer.Length)
            [Text.Encoding]::ASCII.GetString($buffer, 0, $read) -like 'version https://git-lfs*'
        } finally { $stream.Dispose() }
    })
if ($pointers.Count -gt 0) {
    Stop-Package "$($pointers.Count) Content file(s) are Git LFS pointers, for example $($pointers[0].FullName). Run 'git lfs pull' first."
}

foreach ($path in @($root, $OutputDir)) {
    $free = Get-FreeGB $path
    if ($free -lt $MinFreeGB) {
        Stop-Package "Only $free GB free on $([IO.Path]::GetPathRoot($path)); at least $MinFreeGB GB is needed."
    }
}
Write-Step "Free space: $(Get-FreeGB $root) GB on $([IO.Path]::GetPathRoot($root))"

New-Item -ItemType Directory -Force -Path $logDir, $OutputDir | Out-Null
New-Item -ItemType Directory -Path $archive, $staging | Out-Null

# Compile the editor target first so the material commandlet matches this checkout.
$build = Join-Path $engineDir 'Build\BatchFiles\Build.bat'
$editor = Join-Path $engineDir 'Binaries\Win64\UnrealEditor-Cmd.exe'
if (!(Test-Path -LiteralPath (Join-Path $root 'Content\PaddleLeague\Coast\Headlands.png'))) {
    Stop-Package 'Breakwater is missing the Headlands.png panorama.'
}
foreach ($venue in 'Cove','Glasshouse','PocketLeague','Soundcheck','BlueHour','Kiln','PaperValley','NightMail','Totality') {
    if (!(Test-Path -LiteralPath (Join-Path $root "Content\PaddleLeague\Venues\$venue.png"))) {
        Stop-Package "Missing panorama for $venue."
    }
}
Write-Step 'Generating outdoor materials for cooked builds'
& $build PaddleLeagueEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE
if ($LASTEXITCODE -ne 0) { Stop-Package 'Could not build the material commandlet.' }
New-Item -ItemType Directory -Force -Path (Join-Path $root 'Content\PaddleLeague\Styles\Outdoor') | Out-Null
& $editor $project -run=PaddleMaterials -Unattended -NoSound -NoSplash -nop4 -NullRHI "-ModelContextProtocolPort=$ModelContextProtocolPort"
if ($LASTEXITCODE -ne 0) { Stop-Package 'Outdoor material generation failed.' }
foreach ($material in 'M_AlpineSky','M_BreakwaterSky','M_VenueSky','M_BreakwaterTurf','M_LampHaze','M_DuskPaint','M_Ink','M_CourtGrass','M_StadiumTurf','M_AlpineGranite',
    'M_Scenery','M_Humpback','M_ClubGlass','M_MotorNet','M_ClubBank','M_StadiumBank','M_StadiumMetal','M_StadiumRubber','M_StadiumTimber','M_StadiumCloth',
    'M_StadiumMeadow','M_StadiumPaint','M_StadiumLens','T_StadiumGrain','T_StadiumSockets') {
    if (!(Test-Path -LiteralPath (Join-Path $root "Content\PaddleLeague\Styles\Outdoor\$material.uasset"))) {
        Stop-Package "Outdoor material missing: $material"
    }
}

# ---------------------------------------------------------------- RunUAT
$uatArgs = @(
    'BuildCookRun',
    "-project=$project",
    '-noP4',
    '-platform=Win64',
    "-clientconfig=$Configuration",
    "-AdditionalCookerOptions=-ModelContextProtocolPort=$($ModelContextProtocolPort + 1)",
    # This checkout's editor was built above. Only compile its game target
    # here, without attempting to hot reload another checkout's live editor.
    '-build', '-skipbuildeditor', '-ubtargs=-NoHotReloadFromIDE',
    '-cook', '-stage', '-pak', '-iostore', '-compressed', '-prereqs',
    '-nodebuginfo',
    '-archive', "-archivedirectory=$archive",
    "-stagingdirectory=$staging",
    '-utf8output', '-unattended'
)
if ($Clean) { $uatArgs += '-clean' }

Write-Step "Log: $log"
Write-Step 'Running RunUAT BuildCookRun (build, cook, stage, archive). A clean run takes several minutes.'

$writer = New-Object IO.StreamWriter($log, $false, (New-Object Text.UTF8Encoding $false))
$errors = New-Object Collections.Generic.List[string]
try {
    # Cook the game client into the main pak only for an explicitly private build.
    $privateCreated = $false
    if ($Friends) {
        New-Item -ItemType Directory -Path $privateDir | Out-Null
        $privateCreated = $true
        [IO.File]::WriteAllText($clientFile, $friendsSettings)
    }
    $writer.WriteLine("RunUAT: $runUat")
    $writer.WriteLine("Arguments: $($uatArgs -join ' ')")
    $writer.Flush()
    & $runUat @uatArgs 2>&1 | ForEach-Object {
        $line = "$_"
        $writer.WriteLine($line)
        if ($line -match '\*{5,}\s+(\w+) COMMAND (STARTED|COMPLETED)') {
            $step = $Matches[1].Substring(0, 1) + $Matches[1].Substring(1).ToLower()
            Write-Step "$step $($Matches[2].ToLower())"
        } elseif ($line -match 'LogCook: Display: Cooked packages (\d+)') {
            Write-Step "  Cooked $($Matches[1]) packages"
        } elseif ($line -cmatch ': error [A-Z]*\d+:|\bError: |\bERROR: |Fatal error') {
            $errors.Add($line)
            if ($errors.Count -le 10) { Write-Host "  $line" -ForegroundColor Yellow }
        }
    }
    $code = $LASTEXITCODE
} finally {
    $writer.Dispose()
    if ($privateCreated) {
        if (Test-Path -LiteralPath $clientFile) { Remove-Item -LiteralPath $clientFile -Force }
        if (!(Get-ChildItem -LiteralPath $privateDir -Force)) { Remove-Item -LiteralPath $privateDir }
    }
}

if ($code -ne 0) {
    if ($errors.Count -gt 10) { Write-Host "  ... $($errors.Count - 10) more error lines in the log" }
    Stop-Package "RunUAT exited with code $code."
}

# ---------------------------------------------------------------- check and publish
# UAT archives into a platform subfolder.
$incoming = Join-Path $archive 'Windows'
if (-not (Test-Path -LiteralPath $incoming)) { $incoming = $archive }
$exe = Join-Path $incoming 'PaddleLeague.exe'
$binary = if ($Configuration -eq 'Shipping') { 'PaddleLeague-Win64-Shipping.exe' } else { 'PaddleLeague.exe' }
$gameExe = Join-Path $incoming "PaddleLeague\Binaries\Win64\$binary"
foreach ($required in @($exe, $gameExe)) {
    if (-not (Test-Path -LiteralPath $required)) { Stop-Package "The archive is missing $required." }
}
$containers = @(Get-ChildItem -LiteralPath (Join-Path $incoming 'PaddleLeague\Content\Paks') -File -ErrorAction SilentlyContinue)
if (-not ($containers | Where-Object Extension -eq '.utoc')) { Stop-Package 'The archive has no IoStore container (.utoc).' }

# Development-only assets must never ship.
$manifest = Join-Path $incoming 'Manifest_UFSFiles_Win64.txt'
if (Test-Path -LiteralPath $manifest) {
    $leaks = @(Select-String -LiteralPath $manifest -Pattern '/DevProbe/|\\DevProbe\\' -SimpleMatch:$false)
    if ($leaks.Count -gt 0) { Stop-Package "Development-only DevProbe files were staged: $($leaks[0].Line)" }
    Write-Step 'Checked the staged file list: no DevProbe assets.'
} else {
    Stop-Package 'Missing staged file list. Cannot verify DevProbe exclusion.'
}

# Check both the cooked manifest and the loose files before publishing either edition.
$bundled = @(Select-String -LiteralPath $manifest -Pattern 'PaddleFriends\.cfg\b')
if ($bundled.Count -ne [int]$Friends.IsPresent -or
    (Select-String -LiteralPath $manifest -Pattern 'PaddleOnline\.ini\b') -or
    (Get-ChildItem -LiteralPath $incoming -File -Recurse | Where-Object { $_.Name -in 'PaddleOnline.ini','PaddleFriends.cfg' })) {
    Stop-Package 'Unexpected Epic configuration in staged content.'
}
if ($Friends) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Packaging\FriendsTerms.txt') -Destination $incoming
} else {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Packaging\ONLINE.txt') -Destination $incoming
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Packaging\PaddleOnline.ini.example') -Destination (Join-Path $incoming 'PaddleLeague')
}
# The LAN prototype uses Unreal's startup URL support in Development builds.
if ($Configuration -eq 'Development') {
    foreach ($file in 'Host LAN.cmd','Join LAN.cmd','Offline Teams.cmd','LAN.txt') {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot "Packaging\$file") -Destination $incoming
    }
}
$readme = Join-Path $PSScriptRoot 'Packaging\README.txt'
if ($Friends) { $readme = Join-Path $PSScriptRoot 'Packaging\FriendsReadme.txt' }
if (Test-Path -LiteralPath $readme) { Copy-Item -LiteralPath $readme -Destination (Join-Path $incoming 'README.txt') -Force }

Assert-PackageFolder $OutputDir $archive
if ($incoming -ne $archive) { Assert-PackageFolder $archive $incoming }
Assert-PreviousBuild
$previous = Join-Path $OutputDir ".$edition-previous-$runId"
if (Test-Path -LiteralPath $final) { Move-Item -LiteralPath $final -Destination $previous }
try {
    Move-Item -LiteralPath $incoming -Destination $final
} catch {
    if ((Test-Path -LiteralPath $previous) -and !(Test-Path -LiteralPath $final)) {
        Assert-PackageFolder $OutputDir $previous
        Move-Item -LiteralPath $previous -Destination $final
    }
    throw
}
foreach ($folder in @($archive, $previous)) {
    if (Test-Path -LiteralPath $folder) {
        Assert-PackageFolder $OutputDir $folder
        Remove-Item -LiteralPath $folder -Recurse -Force
    }
}
if (!$KeepStaging -and (Test-Path -LiteralPath $staging)) {
    Assert-PackageFolder $stageRoot $staging
    Remove-Item -LiteralPath $staging -Recurse -Force
}

$size = (Get-ChildItem -LiteralPath $final -Recurse -File | Measure-Object Length -Sum).Sum
Write-Step ('Packaged {0:N0} MB into {1}' -f ($size / 1MB), $final)

$gameIni = Get-Content -LiteralPath (Join-Path $root 'Config\DefaultGame.ini')
$projectVersion = ($gameIni | Where-Object { $_ -match '^ProjectVersion=' } | Select-Object -First 1) -replace '^ProjectVersion=', ''
if (-not $projectVersion) { $projectVersion = '0.0.0' }

if ($Zip) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zipPath = Join-Path $OutputDir "PaddleLeague-$projectVersion-Win64-$edition.zip"
    if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
    [IO.Compression.ZipFile]::CreateFromDirectory($final, $zipPath, [IO.Compression.CompressionLevel]::Optimal, $true)
    Write-Step ('Zip: {0} ({1:N0} MB)' -f $zipPath, ((Get-Item -LiteralPath $zipPath).Length / 1MB))
}

if ($Shortcut) {
    $name = if ($edition -eq 'Shipping') { 'Paddle League.lnk' } else { "Paddle League ($edition).lnk" }
    $link = Join-Path ([Environment]::GetFolderPath('Desktop')) $name
    $shell = New-Object -ComObject WScript.Shell
    $item = $shell.CreateShortcut($link)
    $item.TargetPath = Join-Path $final 'PaddleLeague.exe'
    $item.WorkingDirectory = $final
    $item.IconLocation = (Join-Path $final 'PaddleLeague.exe') + ',0'
    $item.Description = "Paddle League $projectVersion ($Configuration)"
    $item.Save()
    Write-Step "Shortcut: $link"
}

Write-Host ''
Write-Host "Done. Start the game with: $(Join-Path $final 'PaddleLeague.exe')" -ForegroundColor Green
