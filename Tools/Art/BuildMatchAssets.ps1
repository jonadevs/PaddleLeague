# Rebuild the shared match skins. Close the editor and build PaddleLeagueEditor first.
[CmdletBinding(DefaultParameterSetName='Match')]
param(
    [Parameter(ParameterSetName='Kestrel')][switch]$Kestrel,
    [Parameter(ParameterSetName='AirPressure')][switch]$AirPressure,
    [Parameter(ParameterSetName='HitBurst')][switch]$HitBurst,
    [Parameter(ParameterSetName='Boosts')][switch]$Boosts,
    [Parameter(ParameterSetName='Sunburst')][switch]$Sunburst,
    [Parameter(ParameterSetName='Lineup')][switch]$Lineup,
    [Parameter(ParameterSetName='Argent')][switch]$Argent,
    [Parameter(ParameterSetName='Kestrel', Mandatory)][string]$Stage06,
    [ValidateRange(1024,65535)][int]$ToolsPort = 18791,
    [string]$Blender = "$env:ProgramFiles\Blender Foundation\Blender 5.3\blender.exe",
    [string]$Engine = (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9\Engine')
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$project = Join-Path $root 'PaddleLeague.uproject'
$editor = Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
$source = Join-Path $root 'Saved\Art\Match'
$generator = switch ($PSCmdlet.ParameterSetName) {
    'Argent'    { 'BuildArgent.py' }
    'Lineup'    { 'BuildLineup.py' }
    'Kestrel'   { 'BuildKestrel.py' }
    default     { 'BuildMatchMeshes.py' }
}
if ($ToolsPort -eq 8000 -or $ToolsPort -in [Net.NetworkInformation.IPGlobalProperties]::GetIPGlobalProperties().GetActiveTcpListeners().Port) {
    throw 'Select an unused -ToolsPort other than 8000.'
}
$inputs = @($source)
if ($Kestrel) {
    $inputs += (Resolve-Path -LiteralPath $Stage06).Path
}
if (!$Sunburst -and !$Boosts -and !$AirPressure -and !$HitBurst) {
    & $Blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python "$PSScriptRoot\Car\$generator" -- @inputs
    if ($LASTEXITCODE -ne 0) { throw 'Blender export failed' }
}

# Compile Kestrel's graphs on first rendered use. The original shared material
# still needs a renderer when bootstrapping from an empty Match folder.
$render = if (Test-Path -LiteralPath "$root\Content\PaddleLeague\Styles\Match\M_MatchSurface.uasset") {
    '-NullRHI'
} else {
    '-AllowCommandletRendering', '-RenderOffscreen'
}
$logName = "MatchAssets-$PID.log"
if ($Kestrel) { $render = @($render) + '-Kestrel' }
if ($Lineup) { $render = @($render) + '-CarLineup' }
if ($Argent) { $render = @($render) + '-Argent' }
$log = Join-Path $root "Saved\Logs\$logName"
# The Python commandlet expands backslash escapes in paths such as \n-vision-74.
$scriptName = if ($AirPressure) { 'BuildAirPressure.py' } elseif ($HitBurst) { 'BuildHitBurst.py' } elseif ($Boosts) { 'BuildBoosts.py' } elseif ($Sunburst) { 'BuildSunburst.py' } else { 'BuildMatchAssets.py' }
$scriptPath = (Join-Path $PSScriptRoot $scriptName).Replace('\', '/')
& $editor $project -run=pythonscript -EnablePlugins=PythonScriptPlugin "-script=$scriptPath" @render -NoSound -Unattended -nop4 -NoSplash "-abslog=$log" "-UserDir=$root\Saved\MatchImport" "-ModelContextProtocolPort=$ToolsPort"
if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $log) -or
    !(Select-String -LiteralPath $log -SimpleMatch 'LogPython: Match import passed' -Quiet)) {
    throw "Match asset import failed. See $log"
}
Select-String -LiteralPath $log -SimpleMatch 'LogPython: Match' | ForEach-Object Line
