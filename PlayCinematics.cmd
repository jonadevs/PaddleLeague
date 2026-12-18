@echo off
setlocal
set "editor=%USERPROFILE%\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
if not exist "%editor%" goto missing
if not exist "%~dp0Binaries\Win64\UnrealEditor-PaddleLeague.dll" goto missing
echo.
echo    Paddle League   /   Match presentation
echo.
echo    1   Soundcheck
echo    2   Totality
echo.
echo    Press Enter or A / Cross during the intro or victory shot to skip.
choice /C 12Q /N /M "Choose 1 or 2 (Q to close)  "
if errorlevel 3 exit /b
if not errorlevel 1 exit /b
if errorlevel 2 (set "venue=Totality") else (set "venue=Soundcheck")
set "port="
for /f %%P in ('powershell.exe -NoProfile -Command "$s=[Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback,0);$s.Start();$s.LocalEndpoint.Port;$s.Stop()"') do set "port=%%P"
if not defined port exit /b 1
if "%port%"=="8000" exit /b 1
start "Paddle League" "%editor%" "%~dp0PaddleLeague.uproject" -game -CinemaDuel -PaddleStyle=%venue% -UserDir="%~dp0Saved\CinemaPlaytest\%venue%" -ModelContextProtocolPort=%port% -nosplash
exit /b
:missing
echo Build PaddleLeagueEditor Win64 Development with Unreal Engine 5.9 first.
pause
exit /b 1
