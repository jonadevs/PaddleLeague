<#
.SYNOPSIS
    Launches a packaged Paddle League build, plays a short scripted session and saves screenshots.

.DESCRIPTION
    Starts <OutputDir>\<Configuration>\PaddleLeague.exe with Unreal Editor closed, waits for the game window,
    then sends real keyboard input: drive in Free Play, start a 1v1 with Enter, boost, open Settings, switch to
    the Video tab and close it again. A second launch checks that a setting changed in the first one is still
    set. Screenshots of the primary monitor go to Saved\PackageSmoke\<time>\.

    The game takes keyboard focus while it runs, so don't type during the test. Packaged games keep their
    settings in %LOCALAPPDATA%\PaddleLeague. The script backs that folder up first and puts it back exactly
    afterwards, so the player's own settings are never changed. Check the screenshots yourself: the script
    only checks that the game starts, stays running, reacts to input and quits cleanly.

.EXAMPLE
    .\Tools\SmokeTestPackage.ps1
#>
[CmdletBinding()]
param(
    [ValidateSet('Shipping', 'Development')]
    [string]$Configuration = 'Shipping',
    [string]$OutputDir,
    # Seconds to wait for the game window.
    [int]$StartTimeout = 90
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = Split-Path -Parent $PSScriptRoot
if (-not $OutputDir) { $OutputDir = Join-Path $root 'Build\Windows' }
$exe = Join-Path $OutputDir "$Configuration\PaddleLeague.exe"
if (-not (Test-Path -LiteralPath $exe)) { throw "No packaged game at $exe. Run Tools\PackageWindows.ps1 first." }
if (Get-Process -Name 'PaddleLeague*' -ErrorAction SilentlyContinue) { throw 'Paddle League is already running. Close it first.' }
$shots = Join-Path $root ("Saved\PackageSmoke\" + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Force -Path $shots | Out-Null

Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class PaddleSmokeInput {
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint code, uint type);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
    public static void Key(byte vk, bool up) {
        uint flags = up ? 2u : 0u;
        if (vk >= 0x25 && vk <= 0x28) flags |= 1u; // arrow keys are extended keys
        keybd_event(vk, (byte)MapVirtualKey(vk, 0), flags, UIntPtr.Zero);
    }
    public static void Focus(IntPtr h) {
        keybd_event(0x12, 0, 0, UIntPtr.Zero); keybd_event(0x12, 0, 2, UIntPtr.Zero); // lets SetForegroundWindow succeed
        ShowWindow(h, 9); SetForegroundWindow(h);
    }
}
'@
[PaddleSmokeInput]::SetProcessDPIAware() | Out-Null
$keys = @{ Enter = 0x0D; Tab = 0x09; Down = 0x28; Right = 0x27; Left = 0x25; F1 = 0x70; W = 0x57; Shift = 0xA0 }

function Save-Shot([string]$Name) {
    $w = [PaddleSmokeInput]::GetSystemMetrics(0); $h = [PaddleSmokeInput]::GetSystemMetrics(1)
    $bmp = New-Object Drawing.Bitmap $w, $h
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen(0, 0, 0, 0, $bmp.Size)
    $small = New-Object Drawing.Bitmap $bmp, ([int]($w / 2)), ([int]($h / 2))
    $path = Join-Path $shots "$Name.png"
    $small.Save($path, [Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose(); $small.Dispose()
    Write-Host "  screenshot $path"
}

function Stop-Game {
    # Close any game this script started, so it can't write the player's settings after they are restored.
    foreach ($process in @(Get-Process -Name 'PaddleLeague*' -ErrorAction SilentlyContinue)) {
        if ($process.MainWindowHandle -ne 0) { $process.CloseMainWindow() | Out-Null }
        if (-not $process.WaitForExit(20000)) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue }
    }
}

function Invoke-Session([string]$Name, [string[]]$Steps) {
    Write-Host "Session '$Name'"
    $launcher = Start-Process -FilePath $exe -PassThru
    try {
        Invoke-Steps $Name $Steps $launcher
    } catch {
        Stop-Game
        throw
    }
}

function Invoke-Steps([string]$Name, [string[]]$Steps, $launcher) {
    $deadline = (Get-Date).AddSeconds($StartTimeout)
    $game = $null
    while (-not $game -and (Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 500
        if ($launcher.HasExited) { throw "The game exited during startup with code $($launcher.ExitCode)." }
        $game = Get-Process -Name 'PaddleLeague*' -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
    }
    if (-not $game) { throw "No game window within $StartTimeout s." }
    $window = $game.MainWindowHandle
    Start-Sleep -Seconds 6   # let the court spawn and the camera settle
    foreach ($step in $Steps) {
        $kind, $arg = $step -split ':', 2
        [PaddleSmokeInput]::Focus($window)
        Start-Sleep -Milliseconds 150
        switch ($kind) {
            'wait' { Start-Sleep -Milliseconds ([int]$arg) }
            'tap' {
                foreach ($k in $arg -split ',') {
                    [PaddleSmokeInput]::Key($keys[$k], $false); Start-Sleep -Milliseconds 80
                    [PaddleSmokeInput]::Key($keys[$k], $true); Start-Sleep -Milliseconds 220
                }
            }
            'hold' {
                $held, $ms = $arg -split '@'
                foreach ($k in $held -split '\+') { [PaddleSmokeInput]::Key($keys[$k], $false) }
                Start-Sleep -Milliseconds ([int]$ms)
                foreach ($k in $held -split '\+') { [PaddleSmokeInput]::Key($keys[$k], $true) }
            }
            'shot' { Save-Shot "$Name-$arg" }
        }
        $game.Refresh()
        if ($game.HasExited) { throw "The game exited during step '$step'." }
    }
    if ([PaddleSmokeInput]::GetForegroundWindow() -ne $window) { Write-Warning 'The game lost keyboard focus during the session; check the screenshots.' }
    $game.CloseMainWindow() | Out-Null
    if (-not $game.WaitForExit(30000)) { $game.Kill(); throw 'The game did not quit within 30 s of closing its window.' }
    if (-not $launcher.WaitForExit(30000)) { throw 'The launcher did not exit.' }
    if ($launcher.ExitCode -ne 0) { throw "The game quit with exit code $($launcher.ExitCode)." }
    Write-Host '  quit cleanly (exit code 0)'
}

# Screenshots and input need an unlocked desktop. A locked session or a remote session without a display fails here.
try { Save-Shot 'desktop-check'; Remove-Item -LiteralPath (Join-Path $shots 'desktop-check.png') }
catch { Remove-Item -LiteralPath $shots -Recurse -Force; throw "Can't capture the screen ($($_.Exception.Message)). Unlock Windows and run the test from the signed-in desktop." }

$userData = Join-Path $env:LOCALAPPDATA 'PaddleLeague'
$backup = Join-Path ([IO.Path]::GetTempPath()) ("PaddleLeagueSmokeBackup-" + [Guid]::NewGuid().ToString('N'))
$hadUserData = Test-Path -LiteralPath $userData
if ($hadUserData) { Copy-Item -LiteralPath $userData -Destination $backup -Recurse }
try {
    # Free Play, a 1v1 with boost, then Settings > Video, where the sixth row down (Show FPS) is switched on.
    Invoke-Session 'first' @(
        'shot:freeplay', 'hold:W@2000', 'shot:driving',
        'tap:Enter', 'wait:5500', 'hold:W+Shift@1500', 'shot:duel',
        'tap:F1', 'wait:600', 'tap:Tab,Tab,Tab', 'wait:300', 'shot:video',
        'tap:Down,Down,Down,Down,Down,Down,Right', 'wait:300', 'shot:showfps', 'tap:F1', 'wait:800')
    # A fresh launch must show the FPS counter in the upper right.
    Invoke-Session 'restart' @('wait:1500', 'shot:fps-kept')
} finally {
    Stop-Game
    Start-Sleep -Seconds 2
    if (Test-Path -LiteralPath $userData) { Remove-Item -LiteralPath $userData -Recurse -Force }
    if (Test-Path -LiteralPath $userData) { throw "Couldn't clear $userData. The original is kept in $backup." }
    if ($hadUserData) {
        New-Item -ItemType Directory -Path $userData | Out-Null
        Copy-Item -Path (Join-Path $backup '*') -Destination $userData -Recurse
        Remove-Item -LiteralPath $backup -Recurse -Force
    }
    Write-Host "Restored $userData to its state before the test."
}
Write-Host ''
Write-Host "Done. Check the screenshots in $shots" -ForegroundColor Green
