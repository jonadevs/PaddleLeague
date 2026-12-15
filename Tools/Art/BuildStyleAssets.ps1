# Run from PowerShell after building PaddleLeagueEditor Win64 Development.
[CmdletBinding()]
param(
    [string]$Blender = "$env:ProgramFiles\Blender Foundation\Blender 5.3\blender.exe",
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9\Engine'),
    [switch]$VerifyReimports
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$project = Join-Path $root 'PaddleLeague.uproject'
$editor = Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
$source = Join-Path $root 'Saved\Art\SM_ScaleProbe.fbx'
$passes = if ($VerifyReimports) { 3 } else { 1 }
for ($pass = 1; $pass -le $passes; ++$pass) {
    Write-Output "Scale probe pass $pass of $passes"
    & $Blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python "$PSScriptRoot\BuildScaleProbe.py" -- $source
    if ($LASTEXITCODE -ne 0) { throw 'Blender export failed' }

    $logName = "StyleAssets-$pass.log"
    $log = Join-Path $root "Saved\Logs\$logName"
    & $editor $project -run=pythonscript -EnablePlugins=PythonScriptPlugin "-script=$PSScriptRoot\BuildStyleAssets.py" -NullRHI -NoSound -Unattended -nop4 -NoSplash "-Log=$logName"
    $code = $LASTEXITCODE
    $lines = Get-Content -LiteralPath $log
    if ($code -ne 0 -or !($lines -match 'LogPython: Paddle scale probe passed')) {
        $lines | Select-String 'Error:|Fatal error' | Select-Object -Last 10
        throw "Unreal import failed. Check $log"
    }
    $lines | Select-String 'LogPython: Probe bounds'
}
