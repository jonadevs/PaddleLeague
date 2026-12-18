@echo off
setlocal
set "editor=%USERPROFILE%\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
if not exist "%editor%" goto missing
if not exist "%~dp0Binaries\Win64\UnrealEditor-PaddleLeague.dll" goto missing
set "port="
for /f %%P in ('powershell.exe -NoProfile -Command "$socket = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback,0); $socket.Start(); $socket.LocalEndpoint.Port; $socket.Stop()"') do set "port=%%P"
if not defined port exit /b 1
start "Paddle League - Offline Teams" /D "%~dp0." "%editor%" "%~dp0PaddleLeague.uproject" /Engine/Maps/Entry?TeamPractice -game -UserDir="%~dp0Saved\TeamPlaytest" -ModelContextProtocolPort=%port% -nosplash
exit /b
:missing
echo Build PaddleLeagueEditor Win64 Development with Unreal Engine 5.9 first.
pause
exit /b 1
