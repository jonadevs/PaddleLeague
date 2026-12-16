@echo off
setlocal
set "editor=%USERPROFILE%\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
if exist "%editor%" if exist "%~dp0Binaries\Win64\UnrealEditor-PaddleLeague.dll" (
    start "Breakwater" "%editor%" "%~dp0PaddleLeague.uproject" -game -Training -PaddleStyle=Breakwater -UserDir="%~dp0Saved\BreakwaterPlaytest" -nosplash
    exit /b
)
echo Build PaddleLeagueEditor Win64 Development with Unreal Engine 5.9 first.
pause
exit /b 1
