@echo off
setlocal
rem Keep the playtest's settings separate from other builds and worktrees.
set "profileDir=%~dp0Saved\KestrelPlaytest"
set "mode=-Kestrel -Training"
if /I "%~1"=="menu" set "mode="
set "game=%~dp0Build\Windows\Development\PaddleLeague.exe"
if exist "%game%" (
    start "Kestrel" "%game%" %mode% -UserDir="%profileDir%" -nosplash
    exit /b
)
set "editor=%USERPROFILE%\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
if exist "%editor%" if exist "%~dp0Binaries\Win64\UnrealEditor-PaddleLeague.dll" (
    start "Kestrel" "%editor%" "%~dp0PaddleLeague.uproject" -game -ModelContextProtocolPort=18792 -ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False %mode% -UserDir="%profileDir%" -nosplash
    exit /b
)
echo Build PaddleLeagueEditor Win64 Development or run Tools\PackageWindows.ps1 -Configuration Development first.
pause
exit /b 1
