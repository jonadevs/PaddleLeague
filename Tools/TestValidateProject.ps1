<#
.SYNOPSIS
    Self-test for the checks in ValidateProject.Checks.ps1, using synthetic logs and temporary folders.
.DESCRIPTION
    Proves that complete, passing automation runs pass and that crashed, interrupted, inconsistent, empty and
    malformed runs fail; that missing LFS files, pointer files, a failed listing and an empty listing fail; and that
    debug files are counted by extension. Needs no Unreal. Exit code 0 when every case behaves as expected.
.EXAMPLE
    .\Tools\TestValidateProject.ps1
#>
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ValidateProject.Checks.ps1')
$temp = Join-Path ([IO.Path]::GetTempPath()) ("PaddleValidateTest " + [Guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Path $temp | Out-Null
$failures = 0; $cases = 0

function Check([string]$Name, $Outcome, [string]$Status, [string]$DetailPattern = '') {
    $script:cases++
    $ok = $Outcome[0] -eq $Status -and (-not $DetailPattern -or $Outcome[1] -match $DetailPattern)
    if (-not $ok) { $script:failures++ }
    Write-Host ('{0}  {1}: {2} - {3}' -f $(if ($ok) { 'ok  ' } else { 'FAIL' }), $Name, $Outcome[0], $Outcome[1]) -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })
}

# Writes a synthetic automation log. Each test is 'Path=Result'; a result of '' means started but never completed.
function New-Log([string]$Name, [int]$Found, [string[]]$Tests, [int]$Performed = -1, [switch]$NoFound, [switch]$NoQueueEnd) {
    $p = '[2026.12.15-10.00.00:000][  1]'
    $lines = @("${p}LogInit: Command Line: -ExecCmds=`"Automation RunTests PaddleLeague`"")
    if (-not $NoFound) { $lines += "${p}LogAutomationCommandLine: Display: Found $Found automation tests based on 'PaddleLeague'" }
    foreach ($test in $Tests) {
        $path, $result = $test -split '=', 2
        $short = ($path -split '\.')[-1]
        $lines += "${p}LogAutomationController: Display: Test Started. Name={$short} Path={$path}"
        if ($result -eq 'Fail') { $lines += "${p}LogAutomationController: Error: Expected 'speed' to be 5, but it was 6. [C:\Src\Test.cpp(12)]" }
        if ($result) { $lines += "${p}LogAutomationController: Display: Test Completed. Result={$result} Name={$short} Path={$path}" }
    }
    if (-not $NoQueueEnd) {
        if ($Performed -lt 0) { $Performed = $Found }
        $lines += "${p}LogAutomationCommandLine: Display: ...Automation Test Queue Empty $Performed tests performed."
        $lines += "${p}LogExit: Display: **** TestExit: Automation Test Queue Empty ****"
    }
    $path = Join-Path $temp "$Name.log"
    [IO.File]::WriteAllLines($path, [string[]]$lines)
    $path
}

try {
    Write-Host 'Automation logs' -ForegroundColor White
    $three = @('PaddleLeague.A=Success', 'PaddleLeague.B=Success', 'PaddleLeague.C=Success')
    Check 'Complete passing run' (Read-TestLog (New-Log 'good' 3 $three) 0) 'Passed' '^3 of 3 tests passed'
    Check 'Packaged run without exit code' (Read-TestLog (New-Log 'good2' 3 $three) $null) 'Passed'
    Check 'A failed test' (Read-TestLog (New-Log 'fail' 3 @('PaddleLeague.A=Success', 'PaddleLeague.B=Fail', 'PaddleLeague.C=Success')) 0) 'Failed' 'PaddleLeague\.B \(Fail\).*speed'
    Check 'Crash after some tests passed' (Read-TestLog (New-Log 'crash' 3 @('PaddleLeague.A=Success', 'PaddleLeague.B=') -NoQueueEnd) 3) 'Failed' 'Queue Empty.*never completed: PaddleLeague\.B.*exited with code 3'
    Check 'Killed between tests (no queue end)' (Read-TestLog (New-Log 'stopped' 3 @('PaddleLeague.A=Success') -NoQueueEnd) 0) 'Failed' 'Queue Empty.*3 tests queued but 1 reported'
    Check 'Clean log but non-zero exit code' (Read-TestLog (New-Log 'exitcode' 3 $three) 1) 'Failed' 'exited with code 1'
    Check 'Queue reports fewer tests than queued' (Read-TestLog (New-Log 'fewer' 3 $three -Performed 2) 0) 'Failed' '3 tests queued but 2 performed'
    Check 'Fewer results than queued' (Read-TestLog (New-Log 'missing' 4 $three -Performed 4) 0) 'Failed' '4 tests queued but 3 reported'
    Check 'Filter matched nothing' (Read-TestLog (New-Log 'none' 0 @()) 0) 'Failed' 'matched no tests'
    Check 'No "Found" line' (Read-TestLog (New-Log 'nofound' 3 $three -NoFound) 0) 'Failed' 'never started'
    $empty = Join-Path $temp 'empty.log'; [IO.File]::WriteAllText($empty, '')
    Check 'Empty log' (Read-TestLog $empty 0) 'Failed' 'empty'
    $junk = Join-Path $temp 'junk.log'; [IO.File]::WriteAllText($junk, "not an unreal log`r`n%%%`r`n")
    Check 'Malformed log' (Read-TestLog $junk 0) 'Failed' 'never started'
    Check 'Missing log' (Read-TestLog (Join-Path $temp 'nope.log') 0) 'Failed' 'no log written'

    Write-Host 'Git LFS' -ForegroundColor White
    $repo = Join-Path $temp 'repo with spaces'
    New-Item -ItemType Directory -Force -Path (Join-Path $repo 'Content\Sub Folder') | Out-Null
    [IO.File]::WriteAllBytes((Join-Path $repo 'Content\Sub Folder\Real Asset.uasset'), [byte[]](1..200 | ForEach-Object { 7 }) * 10)
    [IO.File]::WriteAllText((Join-Path $repo 'Content\Pointer.uasset'), "version https://git-lfs.github.com/spec/v1`noid sha256:abc`nsize 123`n")
    $good = @('8d30ddfa7d * Content/Sub Folder/Real Asset.uasset')
    Check 'Content present (path with spaces)' (Test-LfsListing $repo $good 0 1) 'Passed' '1 LFS files present'
    Check 'Pointer flagged by git (-)' (Test-LfsListing $repo @('8d30ddfa7d - Content/Sub Folder/Real Asset.uasset') 0 1) 'Failed' 'pointer files'
    Check 'Pointer file marked present (*)' (Test-LfsListing $repo ($good + '1234567890 * Content/Pointer.uasset') 0 1) 'Failed' '1 still pointer files \(first: Content/Pointer\.uasset\)'
    Check 'Tracked file missing' (Test-LfsListing $repo ($good + 'abcdef1234 * Content/Gone.uasset') 0 1) 'Failed' '1 missing \(first: Content/Gone\.uasset\)'
    Check 'Listing failed' (Test-LfsListing $repo $good 128 1) 'Failed' 'exit code 128'
    Check 'Rules but nothing listed' (Test-LfsListing $repo @() 0 3) 'Failed' 'listed no files'
    Check 'Malformed listing' (Test-LfsListing $repo @('fatal: not a git repository') 0 1) 'Failed' 'unexpected'
    Check 'No LFS in repository' (Test-LfsListing $repo @() 0 0) 'Passed'

    Write-Host 'Debug files' -ForegroundColor White
    $ship = Join-Path $temp 'Ship [x]'
    New-Item -ItemType Directory -Force -Path (Join-Path $ship 'Bin') | Out-Null
    foreach ($name in 'Game.exe', 'Bin\Game.dll', 'Bin\Notes.txt', 'Bin\Game.pdb', 'Bin\Game.debug') { [IO.File]::WriteAllText((Join-Path $ship $name), 'x') }
    $debug = Get-DebugFiles $ship
    Check 'Counts only .pdb and .debug (bracketed path)' @($(if ($debug.Count -eq 2) { 'Passed' } else { 'Failed' }), "$($debug.Count) debug files") 'Passed'
    Remove-Item -LiteralPath (Join-Path $ship 'Bin\Game.pdb'), (Join-Path $ship 'Bin\Game.debug')
    $debug = Get-DebugFiles $ship
    Check 'No debug files gives 0, not every file' @($(if ($debug.Count -eq 0) { 'Passed' } else { 'Failed' }), "$($debug.Count) debug files") 'Passed'
}
finally {
    Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host ''
Write-Host "$($cases - $failures) of $cases cases behaved as expected" -ForegroundColor $(if ($failures) { 'Red' } else { 'Green' })
exit $(if ($failures) { 1 } else { 0 })
