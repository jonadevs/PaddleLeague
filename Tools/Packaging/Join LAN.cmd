@echo off
cd /d "%~dp0"
echo Paddle League - Join LAN
powershell.exe -NoProfile -Command "$address = Read-Host 'Host IPv4 address'; $ip = $null; if ($address -notmatch '^\d{1,3}(\.\d{1,3}){3}$' -or ![Net.IPAddress]::TryParse($address,[ref]$ip)) { Write-Host 'Invalid IPv4 address'; exit 1 }; Start-Process -FilePath '.\PaddleLeague.exe' -ArgumentList ($ip.ToString() + ':7777')"
if errorlevel 1 pause
