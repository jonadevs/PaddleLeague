@echo off
setlocal
set "editor=%USERPROFILE%\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
if not exist "%editor%" goto missing
if not exist "%~dp0Binaries\Win64\UnrealEditor-PaddleLeague.dll" goto missing
echo.
set "mode=-Training"
set "profile=VenuePlaytest"
if /I "%~1"=="-CinemaDuel" (
    set "mode=-CinemaDuel"
    set "profile=CinemaPlaytest"
    echo    Paddle League   /   Match presentation
    echo    Press Enter or A / Cross during the intro or victory shot to skip.
) else (
    echo    Paddle League   /   Free Play
)
echo.
echo    1   Cove
echo    2   Glasshouse
echo    3   Pocket League
echo    4   Soundcheck
echo    5   Blue Hour
echo    6   Kiln
echo    7   Paper Valley
echo    8   Night Mail
echo    9   Totality
echo    C   Classic
echo    S   Stadium
echo    A   Alpine Dusk
echo    B   Breakwater
echo.
choice /C 123456789CSABQ /N /M "Choose 1-9 or C/S/A/B (Q to close)  "
if errorlevel 14 exit /b
if not errorlevel 1 exit /b
set "pick=%errorlevel%"
if "%pick%"=="1" set "venue=Cove"
if "%pick%"=="2" set "venue=Glasshouse"
if "%pick%"=="3" set "venue=PocketLeague"
if "%pick%"=="4" set "venue=Soundcheck"
if "%pick%"=="5" set "venue=BlueHour"
if "%pick%"=="6" set "venue=Kiln"
if "%pick%"=="7" set "venue=PaperValley"
if "%pick%"=="8" set "venue=NightMail"
if "%pick%"=="9" set "venue=Totality"
if "%pick%"=="10" set "venue=Classic"
if "%pick%"=="11" set "venue=Stadium"
if "%pick%"=="12" set "venue=AlpineDusk"
if "%pick%"=="13" set "venue=Breakwater"
set "port="
for /f %%P in ('powershell.exe -NoProfile -Command "$s=[Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback,0);$s.Start();$s.LocalEndpoint.Port;$s.Stop()"') do set "port=%%P"
if not defined port exit /b 1
if "%port%"=="8000" exit /b 1
start "Paddle League" "%editor%" "%~dp0PaddleLeague.uproject" -game %mode% -PaddleStyle=%venue% -UserDir="%~dp0Saved\%profile%\%venue%" -ModelContextProtocolPort=%port% -nosplash
exit /b
:missing
echo Build PaddleLeagueEditor Win64 Development with Unreal Engine 5.9 first.
pause
exit /b 1
