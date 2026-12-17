@echo off
setlocal
rem Keep the prototype's controls, video preferences and saves separate.
set "profileDir=%~dp0Saved\BikePlaytest"
set "game=%~dp0Build\Windows\Development\PaddleLeague.exe"
set "editor=%USERPROFILE%\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
if exist "%editor%" if exist "%~dp0Binaries\Win64\UnrealEditor-PaddleLeague.dll" (
    start "Bike Playtest" "%editor%" "%~dp0PaddleLeague.uproject" -game -BikePrototype -UserDir="%profileDir%" -nosplash
    exit /b
)
if exist "%game%" (
    start "Bike Playtest" "%game%" -BikePrototype -UserDir="%profileDir%" -nosplash
    exit /b
)
echo Build PaddleLeagueEditor Win64 Development or package a Development build first.
pause
exit /b 1
