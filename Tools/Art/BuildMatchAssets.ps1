# Rebuild the shared match skins. Close the editor and build PaddleLeagueEditor first.
[CmdletBinding()]
param(
    [switch]$Kestrel,
    [switch]$Lineup,
    [ValidateRange(1,65535)][int]$ModelContextProtocolPort,
    [string]$Blender = "$env:ProgramFiles\Blender Foundation\Blender 5.3\blender.exe",
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9\Engine')
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$project = Join-Path $root 'PaddleLeague.uproject'
$editor = Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
$source = Join-Path $root 'Saved\Art\Match'
if ($Lineup -and $Kestrel) { throw 'Choose one set of car meshes per import.' }
$generator = if ($Lineup) { 'BuildLineup.py' } elseif ($Kestrel) { 'BuildKestrel.py' } else { 'BuildMatchMeshes.py' }
& $Blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python "$PSScriptRoot\Car\$generator" -- $source
if ($LASTEXITCODE -ne 0) { throw 'Blender export failed' }

# Only creating the material graph needs shader compilation. Mesh-only reimports reuse the saved material.
$render = if (Test-Path -LiteralPath "$root\Content\PaddleLeague\Styles\Match\M_MatchSurface.uasset") {
    '-NullRHI'
} else {
    '-AllowCommandletRendering', '-RenderOffscreen'
}
$logName = "MatchAssets-$PID.log"
if ($Kestrel) { $render = @($render) + '-Kestrel' }
if ($Lineup) { $render = @($render) + '-CarLineup' }
if ($ModelContextProtocolPort) { $render = @($render) + "-ModelContextProtocolPort=$ModelContextProtocolPort" }
$log = Join-Path $root "Saved\Logs\$logName"
& $editor $project -run=pythonscript -EnablePlugins=PythonScriptPlugin "-script=$PSScriptRoot\BuildMatchAssets.py" @render -NoSound -Unattended -nop4 -NoSplash "-Log=$logName"
if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $log) -or
    !(Select-String -LiteralPath $log -SimpleMatch 'LogPython: Match import passed' -Quiet)) {
    throw "Match asset import failed. See $log"
}
Select-String -LiteralPath $log -SimpleMatch 'LogPython: Match' | ForEach-Object Line
