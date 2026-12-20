# Run after building PaddleLeagueEditor Win64 Development. Each invocation launches a fresh process.
# ClubReview cycles through every venue, starting with -Style, using matched chase, goal and wall views.
[CmdletBinding()]
param(
    [ValidateSet('Screens','Probe','Fit','Review','ClubReview','GoalReview','ShadowRun','WallRun','Fullscreen','Offscreen','Profile')]
    [string]$Mode = 'Screens',
    [ValidateSet('Classic','Stadium','AlpineDusk','Breakwater','Cove','Glasshouse','PocketLeague','Soundcheck','BlueHour','Kiln','PaperValley','NightMail','Totality')]
    [string]$Style = 'Classic',
    [switch]$Kestrel,
    [switch]$CarReview,
    # Review mode only: close views of the Kiln fireboxes, Blue Hour dome base or Soundcheck pendants and speakers.
    [switch]$Detail,
    [ValidateRange(1024,65535)][int]$ToolsPort = 18793,
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9\Engine'),
    # Profile mode only: extra console commands for an experiment, e.g. 'r.Shadow.Virtual.Enable 0'. Profile runs
    # are saved in Saved/StyleRuns/<run> only, never in Saved/StyleFrames.csv.
    [string[]]$ExtraCommands = @(),
    [switch]$Lighting,
    # Custom is Stadium Quality with flat grass and low environment detail.
    [ValidateSet('Performance','Balanced','Quality','Custom')]
    [string]$Preset,
    # Optional path to the packaged Development directory containing PaddleLeague.exe.
    [string]$DevelopmentDir
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$project = Join-Path $root 'PaddleLeague.uproject'
$editor = Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
$logName = if ($Mode -eq 'WallRun') { "StyleWallRun$Style.log" } else { "Style$Mode.log" }
$saved = Join-Path $root 'Saved'
$log = Join-Path $saved "Logs\$logName"
$test = 'PaddleLeague.Style.'
if ($Mode -eq 'WallRun') {
    $test = 'PaddleLeague.Camera'
    $options = '-StyleScreens','-WallViewMotion','-RenderOffscreen','-ResX=3840','-ResY=2160','-UseFixedTimeStep','-FPS=60'
    # Separate court captures can share a PC without competing for the editor's MCP port.
    $options += '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False'
} elseif ($Mode -eq 'ShadowRun') {
    if ($Style -ne 'Stadium') { throw 'ShadowRun requires -Style Stadium.' }
    $test += 'Samples'
    $options = '-StyleScreens','-StyleShadowRun','-RenderOffscreen','-ResX=3840','-ResY=2160','-UseFixedTimeStep','-FPS=60'
    $Lighting = $true
} elseif ($Mode -eq 'GoalReview') {
    $test += 'Samples'
    $options = '-StyleScreens','-GoalShowFilm','-RenderOffscreen','-ResX=1920','-ResY=1080','-UseFixedTimeStep','-FPS=30'
} elseif ($Mode -in 'Screens','Probe','Fit','Review','ClubReview') {
    $test += 'Samples'
    $options = '-StyleScreens','-RenderOffscreen','-ResX=2560','-ResY=1440','-UseFixedTimeStep','-FPS=120'
    if ($Mode -eq 'ClubReview') { $options += '-ClubReview' }
    if ($Mode -eq 'Review') {
        $options += '-StyleReview'
        if ($Style -eq 'Breakwater') { $options += '-CoastReview' }
        if ($Style -in 'Cove','Glasshouse','PocketLeague','Soundcheck','BlueHour','Kiln','PaperValley','NightMail','Totality') { $options += '-VenueReview' }
    }
    if ($Detail) {
        if ($Mode -ne 'Review' -or $Style -notin 'Kiln','BlueHour','Soundcheck') { throw 'Use -Detail with -Mode Review and -Style Kiln, BlueHour or Soundcheck.' }
        $options += '-DetailReview'
    }
    if ($Mode -eq 'Probe') { $options += '-StyleProbe','-DisablePython' }
    # Car and ball fit previews: body, steering, boost, front wheel, roof carry and ground contact.
    if ($Mode -eq 'Fit') { $options += '-StyleFit' }
} else {
    $test += 'FrameTimes'
    $options = '-StyleFrames','-ResX=3840','-ResY=2160'
    if ($Mode -eq 'Fullscreen') {
        # Use physical pixels even when the Windows desktop is scaled (e.g. 150% on a 4K monitor).
        # Explicit 'f' selects fullscreen even if the user's preferred mode is borderless.
        $options += '-fullscreen','-Res=3840x2160f','-ini:Engine:[/Script/Engine.UserInterfaceSettings]:bAllowHighDPIInGameMode=True,[/Script/Engine.UserInterfaceSettings]:bAllowHighDpiWhenUnattended=True'
    } else {
        $options += '-RenderOffscreen'
    }
    # Offscreen timing plus one ProfileGPU pass tree per view in the log, after that view's measured frames.
    if ($Mode -eq 'Profile') { $options += '-StyleProfile' }
}
if ($CarReview) {
    if ($Mode -ne 'Screens') { throw 'Use -CarReview with Screens.' }
    $options += '-CarReview'
}
if ($Kestrel) {
    if ($Mode -notin 'Screens','Fit','Review','ClubReview') { throw 'Use -Kestrel with Screens, Fit, Review or ClubReview.' }
    $options += '-Kestrel'
}
if ($Lighting) {
    if ($Style -ne 'Stadium' -or $Mode -notin 'Screens','Review','ShadowRun','Offscreen','Fullscreen') {
        throw 'Use -Lighting with -Style Stadium and -Mode Screens, Review, ShadowRun, Offscreen or Fullscreen.'
    }
    $options += '-StyleLighting'
}
if ($Preset) {
    if ($Lighting -or $Mode -notin 'Fullscreen','Offscreen') { throw '-Preset requires standard Fullscreen or Offscreen timing views.' }
    if ($Preset -eq 'Custom' -and $Style -ne 'Stadium') { throw 'The Custom benchmark requires Stadium.' }
    $options += "-StylePreset=$Preset", '-NoSaveConfig'
    $logName = "Style$Mode-$Style-$Preset.log"
    $log = Join-Path $saved "Logs\$logName"
}
if ($ExtraCommands.Count -and $Mode -ne 'Profile') { throw '-ExtraCommands only works with -Mode Profile, so experiments never enter the timing history.' }
$setup = @('r.ScreenPercentage 100','r.DynamicRes.OperationMode 0','r.VSync 0','t.MaxFPS 0')
if ($Preset) { $setup += 'r.DynamicGlobalIlluminationMethod','r.ReflectionMethod','r.AntiAliasingMethod' }
if ($Mode -eq 'Profile') { $setup += 'r.ProfileGPU.ShowUI 0' }
$commands = (($setup + $ExtraCommands + "Automation RunTests $test") -join ',')
if ($DevelopmentDir) {
    $profile = Join-Path $saved 'StyleRuns\Development'
    $log = Join-Path $profile "Saved\Logs\$logName"
}
$arguments = @('-NoGamepad','-Unattended','-NoSound','-nosplash',"-PaddleStyle=$Style",'-ForceRes') + $options
if ($DevelopmentDir) {
    if (!$Preset) { throw 'Packaged timing requires -Preset.' }
    $binary = Join-Path $DevelopmentDir 'PaddleLeague\Binaries\Win64\PaddleLeague.exe'
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $log) | Out-Null
    $arguments += @("`"-ExecCmds=$commands`"", '"-TestExit=Automation Test Queue Empty"', "`"-UserDir=$profile`"", "`"-abslog=$log`"")
    Write-Output "Running $test ($Style, $Mode). Log: $log"
    $game = Start-Process -FilePath $binary -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
    $code = $game.ExitCode
} else {
    if ($ToolsPort -eq 8000 -or $ToolsPort -in [Net.NetworkInformation.IPGlobalProperties]::GetIPGlobalProperties().GetActiveTcpListeners().Port) {
        throw 'Select an unused -ToolsPort other than 8000.'
    }
    if ($CarReview -or $Mode -in 'ClubReview','GoalReview') {
        $profile = Join-Path $saved "CarReview-$PID"
        if ($Mode -eq 'ClubReview') { $profile = Join-Path $saved "ClubReview-$PID" }
        if ($Mode -eq 'GoalReview') { $profile = Join-Path $saved "GoalReview-$Style-$PID" }
        $log = Join-Path $profile "Saved\Logs\$logName"
        $arguments += "-UserDir=$profile"
    }
    Write-Output "Running $test ($Style, $Mode). Log: $log"
    & $editor $project -game "-ModelContextProtocolPort=$ToolsPort" @arguments "-ExecCmds=$commands" '-TestExit=Automation Test Queue Empty' "-Log=$logName"
    $code = $LASTEXITCODE
}
$lines = Get-Content -LiteralPath $log
$expected = if ($Mode -eq 'WallRun') { "$test.Enclosure", "$test.LocalFade", "$test.WallView" } else { $test }
$success = $true
if ($lines -match 'Failed to compile Material .*Default Material will be used') {
    Write-Warning 'A material failed to compile. Rejecting the fallback rendering.'
    $success = $false
}
foreach ($path in $expected) {
    if (!($lines -match ('Test Completed\. Result=\{Success\}.*Path=\{' + [regex]::Escape($path) + '\}'))) {
        Write-Warning "Missing successful result for $path"
        $success = $false
    }
}
if ($Mode -eq 'Probe' -and ($lines -match 'LogPython: (Python enabled|Using Python)')) {
    throw "Python unexpectedly active during the runtime probe. Check $log"
}
if ($code -ne 0 -or !$success) {
    $lines | Select-String 'Error:|Fatal error' | Select-Object -Last 10
    throw "Capture failed. Check $log"
}
$lines | Select-String 'Style capture .*StyleRuns/|Test Completed\. Result='
