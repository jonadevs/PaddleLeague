# Checks used by ValidateProject.ps1. They only read logs, listings and folders, so TestValidateProject.ps1 can
# prove them with synthetic input. Each returns @(status, detail): status is Passed, Failed or Unavailable.

# Decides whether an Unreal automation run finished and passed, from its log and the process exit code.
# Completion comes from Unreal's own output, never from a fixed test count:
#   "Found <N> automation tests based on '<filter>'"         how many tests were queued
#   "Test Started. ... Path={X}" / "Test Completed. Result={R} ... Path={X}"   each test
#   "...Automation Test Queue Empty <M> tests performed."    the queue ran to the end
function Read-TestLog([string]$Log, $ExitCode) {
    if (-not (Test-Path -LiteralPath $Log)) { return @('Failed', 'no log written') }
    $lines = @(Get-Content -LiteralPath $Log -ErrorAction SilentlyContinue)
    if ($lines.Count -eq 0) { return @('Failed', 'the log is empty') }

    $found = @($lines | Select-String -Pattern 'Found (\d+) automation tests based on' | ForEach-Object { [int]$_.Matches[0].Groups[1].Value })
    $empty = @($lines | Select-String -Pattern 'Automation Test Queue Empty (\d+) tests performed' | ForEach-Object { [int]$_.Matches[0].Groups[1].Value })
    $started = @($lines | Select-String -Pattern 'Test Started\. Name=\{[^}]*\} Path=\{([^}]*)\}' | ForEach-Object { $_.Matches[0].Groups[1].Value })
    $results = @{}
    foreach ($match in ($lines | Select-String -Pattern 'Test Completed\. Result=\{(\w+)\} Name=\{[^}]*\} Path=\{([^}]*)\}')) {
        $results[$match.Matches[0].Groups[2].Value] = $match.Matches[0].Groups[1].Value
    }
    $passed = @($results.Keys | Where-Object { $results[$_] -eq 'Success' })
    $failed = @($results.Keys | Where-Object { $results[$_] -ne 'Success' } | Sort-Object | ForEach-Object { "$_ ($($results[$_]))" })
    $unfinished = @($started | Where-Object { -not $results.ContainsKey($_) } | Sort-Object -Unique)

    $problems = New-Object System.Collections.Generic.List[string]
    if ($found.Count -eq 0) { $problems.Add('no "Found N automation tests" line: the tests never started, or the log is not an automation log') }
    elseif ($found[-1] -eq 0) { $problems.Add('the filter matched no tests') }
    if ($empty.Count -eq 0) { $problems.Add('no "Automation Test Queue Empty" line: the run stopped before the queue finished') }
    if ($unfinished.Count) { $problems.Add("started but never completed: $($unfinished -join ', ')") }
    if ($found.Count -and $empty.Count -and $found[-1] -ne $empty[-1]) { $problems.Add("$($found[-1]) tests queued but $($empty[-1]) performed") }
    if ($found.Count -and $found[-1] -ne $results.Count) { $problems.Add("$($found[-1]) tests queued but $($results.Count) reported a result") }
    if ($null -ne $ExitCode -and "$ExitCode" -ne '' -and [int]$ExitCode -ne 0) { $problems.Add("the process exited with code $ExitCode") }

    if ($failed.Count) {
        $first = @($lines | Select-String -Pattern 'LogAutomationController: Error: (?!Test Completed)(.*)' | Select-Object -First 3 |
            ForEach-Object { $_.Matches[0].Groups[1].Value -replace ' \[[A-Z]:\\.*$', '' })
        $problems.Insert(0, "$($failed.Count) failed: $($failed -join ', ')$(if ($first.Count) { '. ' + ($first -join ' | ') })")
    }
    if ($problems.Count) { return @('Failed', "$($passed.Count) passed. $($problems -join '; ')") }
    @('Passed', "$($passed.Count) of $($found[-1]) tests passed, queue completed")
}

# Checks Git LFS content from the output of `git lfs ls-files` (one "<oid> <*|-> <path>" line per file; '*' means the
# content is present, '-' means only the pointer is checked out). Every listed file must exist and must not still be a
# pointer. $Patterns is the number of filter=lfs rules in .gitattributes: rules with no files listed means the
# listing went wrong.
function Test-LfsListing([string]$Root, [string[]]$Listing, [int]$ExitCode, [int]$Patterns) {
    if ($ExitCode -ne 0) { return @('Failed', "git lfs ls-files failed with exit code $ExitCode, so LFS content could not be checked") }
    $entries = @()
    foreach ($line in @($Listing | Where-Object { $_ -and $_.Trim() })) {
        if ($line -notmatch '^([0-9a-f]{6,64}) ([*-]) (.+)$') { return @('Failed', "unexpected git lfs ls-files line: '$line'") }
        $entries += [pscustomobject]@{ Present = $Matches[2] -eq '*'; Path = $Matches[3] }
    }
    if ($entries.Count -eq 0) {
        if ($Patterns -gt 0) { return @('Failed', ".gitattributes has $Patterns LFS rule(s) but git lfs ls-files listed no files") }
        return @('Passed', 'no LFS files in this repository')
    }
    $missing = @(); $pointers = @()
    foreach ($entry in $entries) {
        $path = Join-Path $Root $entry.Path
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { $missing += $entry.Path; continue }
        $isPointer = -not $entry.Present
        if (-not $isPointer -and (Get-Item -LiteralPath $path).Length -lt 1024) {
            $isPointer = (Get-Content -LiteralPath $path -TotalCount 1) -like 'version https://git-lfs*'
        }
        if ($isPointer) { $pointers += $entry.Path }
    }
    $problems = @()
    if ($missing.Count) { $problems += "$($missing.Count) missing (first: $($missing[0])); restore them with git checkout or git lfs pull" }
    if ($pointers.Count) { $problems += "$($pointers.Count) still pointer files (first: $($pointers[0])); run git lfs pull" }
    if ($problems.Count) { return @('Failed', "of $($entries.Count) LFS files: $($problems -join '; ')") }
    @('Passed', "$($entries.Count) LFS files present")
}

# Debug symbol files in a folder. Filters on the extension: in Windows PowerShell 5.1, Get-ChildItem ignores
# -Include when it is combined with -LiteralPath, and would return every file.
function Get-DebugFiles([string]$Path) {
    @(Get-ChildItem -LiteralPath $Path -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.Extension -in '.pdb', '.debug', '.sym' })
}
