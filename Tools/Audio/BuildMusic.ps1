# Render Paddle League's music and import it. Close the editor and build PaddleLeagueEditor first.
# -RenderOnly writes the WAV files and Measurements.json without touching the assets.
[CmdletBinding()]
param(
    [switch]$RenderOnly,
    [ValidateRange(1024,65535)][int]$ToolsPort = 18792,
    # Any Python with numpy will do.
    [string]$Python,
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9\Engine')
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$output = Join-Path $root 'Saved\Music'
if (!$Python) {
    $Python = Get-ChildItem "$env:ProgramFiles\Blender Foundation\Blender *\*\python\bin\python.exe" -ErrorAction SilentlyContinue |
        Sort-Object FullName | Select-Object -Last 1 -ExpandProperty FullName
    if (!$Python) { throw 'Install Blender or name a Python that has numpy with -Python.' }
}
if (!$RenderOnly -and ($ToolsPort -eq 8000 -or
    $ToolsPort -in [Net.NetworkInformation.IPGlobalProperties]::GetIPGlobalProperties().GetActiveTcpListeners().Port)) {
    throw 'Select an unused -ToolsPort other than 8000.'
}
& $Python "$PSScriptRoot\RenderMusic.py" $output
if ($LASTEXITCODE -ne 0) { throw 'Music render failed' }
if ($RenderOnly) { return }

$log = Join-Path $root "Saved\Logs\MusicImport-$PID.log"
$env:PADDLE_MUSIC = $output.Replace('\', '/')
try {
    & (Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe') (Join-Path $root 'PaddleLeague.uproject') -run=pythonscript `
        -EnablePlugins=PythonScriptPlugin "-script=$("$PSScriptRoot\ImportMusic.py".Replace('\', '/'))" -NullRHI -NoSound `
        -Unattended -nop4 -NoSplash "-abslog=$log" "-UserDir=$root\Saved\MusicImport" "-ModelContextProtocolPort=$ToolsPort"
    $code = $LASTEXITCODE
} finally {
    Remove-Item Env:PADDLE_MUSIC
}
if ($code -ne 0 -or !(Test-Path -LiteralPath $log) -or
    !(Select-String -LiteralPath $log -SimpleMatch 'LogPython: Music import passed' -Quiet)) {
    throw "Music import failed. See $log"
}
Select-String -LiteralPath $log -SimpleMatch 'LogPython: Music' | ForEach-Object Line
