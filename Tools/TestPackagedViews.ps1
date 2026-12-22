# Run the cooked game's camera, menu and video tests without desktop input or screen capture.
[CmdletBinding()]
param([string]$DevelopmentDir)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$DevelopmentDir) { $DevelopmentDir = Join-Path $root 'Build\Windows\Development' }
$exe = Join-Path $DevelopmentDir 'PaddleLeague\Binaries\Win64\PaddleLeague.exe'
if (!(Test-Path -LiteralPath $exe)) { throw "Package Development first. Missing $exe" }
$profile = Join-Path $root ('Saved\PackageSmoke\Rendered-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $profile | Out-Null
$log = Join-Path $profile 'Gameplay.log'
$tests = 'Control.BallCamAndPickup','Practice.WallDriveAndCamera','Menu.Flow','Menu.FreePlayHUD','Menu.Views','Settings.Video','Settings.StyleSwitch','Style.Swap'
$filter = ($tests | ForEach-Object { "PaddleLeague.$_" }) -join '+'
$arguments = @('-Training','-RenderOffscreen','-unattended','-nosound','-NoGamepad','-DisablePlugins=XInputDevice','-UseFixedTimeStep','-FPS=60',
    '-ResX=1920','-ResY=1080','-ForceRes','-ControlScreens','-PaddleWallScreens','-VideoScreens','-MenuScreens',
    ('"-ExecCmds=Automation RunTests ' + $filter + '"'), '"-TestExit=Automation Test Queue Empty"',
    ('"-UserDir=' + $profile + '"'), ('"-abslog=' + $log + '"'))
Write-Host "Running packaged gameplay tests. Log: $log"
$game = Start-Process -FilePath $exe -ArgumentList $arguments -Wait -PassThru -WindowStyle Hidden
. (Join-Path $PSScriptRoot 'ValidateProject.Checks.ps1')
$outcome = Read-TestLog $log $game.ExitCode
if ($outcome[0] -ne 'Passed') { throw $outcome[1] }
$lines = Get-Content -LiteralPath $log
foreach ($test in $tests) {
    if (!($lines -match ('Test Completed\. Result=\{Success\}.*Path=\{PaddleLeague\.' + [regex]::Escape($test) + '\}'))) {
        throw "Missing $test in $log"
    }
}
$shots = Join-Path $profile 'Saved\Screenshots\Windows'
foreach ($name in 'Video','FPS','Stiffness','Hood','Left','Right','Wall4','Jump4',
    'Slim','Dial','Segments','Number','Guide','PausePad','PauseKeyboard','MeterPreview',
    'Home','HomeSettings','Controls','Camera','Binding','View110','View90','Stick','Court','Audio','Keyboard','Pause','Confirm') {
    $file = Get-Item -LiteralPath (Join-Path $shots "$name.png")
    if (!$file.Length) { throw "Empty capture $name.png" }
}
Write-Host "$($outcome[1]). Review captures in $shots"
