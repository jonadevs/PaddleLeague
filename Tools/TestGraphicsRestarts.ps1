<#
.SYNOPSIS
    Checks that graphics choices survive two real restarts of the game.

.DESCRIPTION
    Runs PaddleLeague.Settings.GraphicsRestart in three separate game processes that share one test save slot:
      1. writes a settings save from the build before graphics settings, then saves graphics choices on top of it;
      2. after the first restart, checks them and changes one;
      3. after the second restart, checks that the later change stuck, then deletes the test slot.
    The player's own settings slot is never touched. Build the editor target first. Each step takes about 20 s.

.EXAMPLE
    .\Tools\TestGraphicsRestarts.ps1
#>
[CmdletBinding()]
param(
    # The Unreal Engine 5.9 installation: its root folder or its Engine folder.
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9')
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$project = Join-Path $root 'PaddleLeague.uproject'
if (Test-Path -LiteralPath (Join-Path $Engine 'Engine')) { $Engine = Join-Path $Engine 'Engine' }
$editor = Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
if (-not (Test-Path -LiteralPath $editor)) { throw "UnrealEditor-Cmd.exe not found under $Engine. Pass -Engine." }

$logs = Join-Path $root 'Saved\Logs'
New-Item -ItemType Directory -Force -Path $logs | Out-Null
$failed = $false
foreach ($step in 1..3) {
    $log = Join-Path $logs "GraphicsRestart-$step.log"
    $arguments = @($project, '-game', '-Training', '-NullRHI', '-NoGamepad', '-Unattended', '-NoSound', '-stdout',
        '-UseFixedTimeStep', '-FPS=120', "-PaddleGraphicsRestart=$step",
        '-ExecCmds=Automation RunTests PaddleLeague.Settings.GraphicsRestart', '-TestExit=Automation Test Queue Empty')
    & $editor @arguments *> $log
    $result = Select-String -LiteralPath $log -Pattern 'Test Completed\. Result=\{(\w+)\}' | Select-Object -Last 1
    $checked = Select-String -LiteralPath $log -Pattern "Restart step $step checked" -Quiet
    if ($result -and $result.Matches[0].Groups[1].Value -eq 'Success' -and $checked) {
        Write-Host "Step $step passed"
    } else {
        Write-Host "Step $step FAILED. Log: $log" -ForegroundColor Red
        Select-String -LiteralPath $log -Pattern 'Error: ' | Select-Object -First 10 | ForEach-Object { Write-Host "  $($_.Line)" }
        $failed = $true
        break
    }
}
if ($failed) { exit 1 }
Write-Host 'Graphics choices survived two restarts.'
