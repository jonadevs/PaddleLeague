<#
.SYNOPSIS
    Launches a packaged Paddle League build, plays a short scripted session and saves screenshots.

.DESCRIPTION
    Starts <OutputDir>\<Configuration>\PaddleLeague.exe with Unreal Editor closed, waits for the game window,
    then sends real keyboard input: drive in Free Play, start a 1v1 from the main menu, boost, open Settings, switch to
    the Video tab and close it again. A second launch checks that a setting changed in the first one is still
    set. Screenshots of the primary monitor go to Saved\PackageSmoke\<time>\.

    The game takes keyboard focus while it runs, so don't type during the test. Both launches use the
    same isolated Unreal -UserDir under the screenshot folder. Check the screenshots for the expected UI.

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
$shots = Join-Path $root ("Saved\PackageSmoke\" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$userDir = Join-Path $shots 'TestProfile'
$binary = if ($Configuration -eq 'Shipping') { 'PaddleLeague-Win64-Shipping.exe' } else { 'PaddleLeague.exe' }
$gamePath = (Resolve-Path -LiteralPath (Join-Path $OutputDir "$Configuration\PaddleLeague\Binaries\Win64\$binary")).Path
New-Item -ItemType Directory -Path $userDir | Out-Null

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
$keys = @{ Enter = 0x0D; C = 0x43; M = 0x4D; Up = 0x26; Tab = 0x09; Down = 0x28; Right = 0x27; Left = 0x25; Esc = 0x1B; W = 0x57; Shift = 0xA0 }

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

function Get-TestGame {
    Get-Process -Name 'PaddleLeague*' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -eq $gamePath -or $_.Path -eq $exe }
}

function Stop-Game {
    # Close any game this script started, so it can't write the player's settings after they are restored.
    foreach ($process in @(Get-TestGame)) {
        if ($process.MainWindowHandle -ne 0) { $process.CloseMainWindow() | Out-Null }
        if (-not $process.WaitForExit(20000)) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue }
    }
}

function Invoke-Session([string]$Name, [string[]]$Steps) {
    Write-Host "Session '$Name'"
    $launcher = Start-Process -FilePath $exe -ArgumentList ('-nosplash -UserDir="' + $userDir + '"') -PassThru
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
        $game = Get-TestGame | Where-Object { $_.Path -eq $gamePath -and $_.MainWindowHandle -ne 0 } | Select-Object -First 1
    }
    if (-not $game) { throw "No game window within $StartTimeout s." }
    Start-Sleep -Seconds 6   # let the court spawn and the camera settle
    # Unreal can replace its startup window before the first rendered frame.
    $game.Refresh()
    $window = $game.MainWindowHandle
    if ($game.HasExited -or $window -eq [IntPtr]::Zero) { throw 'No game window after startup. Stopping input.' }
    if ([PaddleSmokeInput]::GetForegroundWindow() -ne $window) { [PaddleSmokeInput]::Focus($window) }
    foreach ($step in $Steps) {
        $kind, $arg = $step -split ':', 2
        if ($game.HasExited) { throw 'Game exited. Stopping input.' }
        Start-Sleep -Milliseconds 150
        if ([PaddleSmokeInput]::GetForegroundWindow() -ne $window) { throw 'Game lost focus. Stopping input.' }
        switch ($kind) {
            'wait' { Start-Sleep -Milliseconds ([int]$arg) }
            'tap' {
                foreach ($k in $arg -split ',') {
                    if ([PaddleSmokeInput]::GetForegroundWindow() -ne $window) { throw 'Game lost focus. Stopping input.' }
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
            'quit' {
                [PaddleSmokeInput]::Key($keys['Enter'], $false)
                Start-Sleep -Milliseconds 80
                [PaddleSmokeInput]::Key($keys['Enter'], $true)
                if (-not $game.WaitForExit(30000)) { throw 'Menu Quit did not close the game.' }
                if (-not $launcher.WaitForExit(30000) -or $launcher.ExitCode -ne 0) { throw 'Menu Quit failed.' }
                Write-Host '  menu Quit exited cleanly'
                return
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

# Verify access to the interactive desktop before launching without saving a desktop image.
$pixel = New-Object Drawing.Bitmap 1, 1
$graphics = [Drawing.Graphics]::FromImage($pixel)
try { $graphics.CopyFromScreen(0, 0, 0, 0, $pixel.Size) }
catch { throw "Unlock Windows and run the test from the signed-in desktop." }
finally { $graphics.Dispose(); $pixel.Dispose() }

try {
    # Free Play, a 1v1 with boost, then Settings > Video, where the sixth row down (Show FPS) is switched on,
    # then Interface for the boost meter and ball cam indicator.
    # The fresh profile opens on the Start here card. Dismiss it, which focuses Play.
    Invoke-Session 'first' @(
        'shot:first-launch', 'tap:Down,Enter', 'wait:300', 'shot:home',
        'tap:Down,Down,Enter,Right', 'wait:700', 'shot:garage', 'tap:Enter',
        'tap:Up,Enter', 'wait:300', 'shot:practice', 'tap:Enter', 'wait:900', 'shot:freeplay', 'hold:W@2000', 'shot:driving',
        'tap:Esc', 'shot:pause', 'tap:M', 'wait:700',
        # Home opens on Free Play again. Back, up to Play, Against bots, 1v1.
        'tap:Esc,Up,Enter,Down,Enter', 'wait:300', 'shot:bots', 'tap:Enter', 'wait:5500', 'hold:W+Shift@1500', 'shot:duel',
        'tap:Esc', 'wait:600', 'shot:bindings', 'tap:Tab', 'wait:400', 'shot:camera',
        'tap:Tab,Tab', 'wait:300', 'shot:video',
        'tap:Down,Down,Down,Down,Down,Down,Right', 'wait:300', 'shot:showfps',
        'tap:Tab,Right', 'shot:meter', 'tap:Down,Right', 'shot:ballcam',
        'tap:M', 'shot:confirm', 'tap:Right,Enter', 'wait:1000', 'tap:C', 'wait:600', 'shot:courts',
        'tap:Right,Enter', 'wait:1500', 'shot:classic', 'tap:Right,Enter', 'wait:1500', 'shot:alpine',
        'tap:C', 'wait:1000', 'tap:Esc,M', 'wait:800', 'shot:home-alpine', 'tap:Esc,Up,Up,Up', 'quit:menu')
    if (!(Test-Path -LiteralPath (Join-Path $userDir 'Saved\SaveGames\PaddleControllerBindings.sav'))) {
        throw 'No settings save in the test profile. Check the input and -UserDir.'
    }
    # A fresh launch must show the FPS counter and Modern Rally in the Garage.
    Invoke-Session 'restart' @('wait:1500', 'shot:fps-kept', 'tap:Down,Down,Enter', 'wait:700',
        'shot:garage-kept', 'tap:Enter,Down,Down,Down', 'quit:menu')
} finally {
    Stop-Game
}
Write-Host ''
Write-Host "Done. Check the screenshots in $shots" -ForegroundColor Green
