@echo off
cd /d "%~dp0"
echo Paddle League - LAN host
echo Share the address for your active Wi-Fi or Ethernet connection with your opponent.
powershell.exe -NoProfile -Command "Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway } | ForEach-Object { Write-Host $_.InterfaceAlias $_.IPv4Address.IPAddress }"
echo Waiting for the other player. You may close this window after copying the address.
start "" ".\PaddleLeague.exe" /Engine/Maps/Entry?listen -port=7777
pause
