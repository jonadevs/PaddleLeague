@echo off
setlocal
set "editor=%USERPROFILE%\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
if not exist "%editor%" goto missing
if not exist "%~dp0Binaries\Win64\UnrealEditor-PaddleLeague.dll" goto missing
echo.
echo    Paddle League   /   Free Play
echo.
echo    1   Cove
echo    2   Glasshouse
echo    3   Pocket League
echo.
choice /C 123Q /N /M "Choose 1, 2 or 3 (Q to close)  "
if errorlevel 4 exit /b
if errorlevel 3 (set "venue=PocketLeague") else if errorlevel 2 (set "venue=Glasshouse") else (set "venue=Cove")
for /f %%P in ('powershell.exe -NoProfile -Command "$s=[Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback,0);$s.Start();$s.LocalEndpoint.Port;$s.Stop()"') do set "port=%%P"
if not defined port exit /b 1
start "Paddle League" "%editor%" "%~dp0PaddleLeague.uproject" -game -Training -PaddleStyle=%venue% -UserDir="%~dp0Saved\VenuePlaytest\%venue%" -ModelContextProtocolPort=%port% -nosplash
exit /b
:missing
echo Build PaddleLeagueEditor Win64 Development with Unreal Engine 5.9 first.
pause
exit /b 1
