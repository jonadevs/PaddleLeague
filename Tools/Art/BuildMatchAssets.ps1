# Rebuild the shared match skins. Close the editor and build PaddleLeagueEditor first.
[CmdletBinding()]
param(
    [switch]$Kestrel,
    [switch]$Lineup,
    [string]$Blend,
    [ValidateRange(1024,65535)][int]$ToolsPort = 18791,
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
if ($ToolsPort -eq 8000 -or $ToolsPort -in [Net.NetworkInformation.IPGlobalProperties]::GetIPGlobalProperties().GetActiveTcpListeners().Port) {
    throw 'Select an unused -ToolsPort other than 8000.'
}
$scene = @()
if ($Kestrel) {
    if (!$Blend) { throw 'Supply the finished Kestrel Line model with -Blend.' }
    $scene += (Resolve-Path -LiteralPath $Blend).Path
}
& $Blender --background --factory-startup --disable-autoexec @scene --python-exit-code 1 --python "$PSScriptRoot\Car\$generator" -- $source
if ($LASTEXITCODE -ne 0) { throw 'Blender export failed' }

# Compile Line's graphs on first rendered use. The original shared material
# still needs a renderer when bootstrapping from an empty Match folder.
$render = if (Test-Path -LiteralPath "$root\Content\PaddleLeague\Styles\Match\M_MatchSurface.uasset") {
    '-NullRHI'
} else {
    '-AllowCommandletRendering', '-RenderOffscreen'
}
$logName = "MatchAssets-$PID.log"
if ($Kestrel) { $render = @($render) + '-Kestrel' }
if ($Lineup) { $render = @($render) + '-CarLineup' }
$log = Join-Path $root "Saved\Logs\$logName"
& $editor $project -run=pythonscript -EnablePlugins=PythonScriptPlugin "-script=$PSScriptRoot\BuildMatchAssets.py" @render -NoSound -Unattended -nop4 -NoSplash "-abslog=$log" "-UserDir=$root\Saved\MatchImport" "-ModelContextProtocolPort=$ToolsPort"
if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $log) -or
    !(Select-String -LiteralPath $log -SimpleMatch 'LogPython: Match import passed' -Quiet)) {
    throw "Match asset import failed. See $log"
}
Select-String -LiteralPath $log -SimpleMatch 'LogPython: Match' | ForEach-Object Line
