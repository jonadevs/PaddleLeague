# Included only by PackageWindows.ps1 -Friends. Do not copy the whole profile,
# unrelated sections, comments or other credentials into the distributable.
function Read-FriendsSettings([string]$Path) {
    $values = @{}
    $section = ''
    $approved = ''
    foreach ($line in (Get-Content -LiteralPath $Path -ErrorAction Stop)) {
        $line = $line.Trim()
        if ($line -match '^\[(.+)\]$') { $section = $Matches[1]; continue }
        if ($section -eq 'PrivatePlaytest' -and $line -match '^FriendsClientId=(.+)$') {
            $approved = $Matches[1]
        }
        if ($section -ne 'Epic' -or $line -notmatch '^(ProductId|SandboxId|DeploymentId|ClientId|ClientSecret)=(.*)$') { continue }
        $key, $value = $Matches[1], $Matches[2]
        if ($values.ContainsKey($key) -or $value -notmatch '^[A-Za-z0-9._+/=-]{20,128}$') {
            throw "Duplicate or invalid $key in the local Epic profile."
        }
        $values[$key] = $value
    }
    if ($values.Count -ne 5 -or $approved -cne $values.ClientId) {
        throw 'Missing Epic settings or unapproved client. See Tools\Packaging\ONLINE.txt.'
    }
    $settings = @('[Epic]')
    foreach ($key in 'ProductId','SandboxId','DeploymentId','ClientId','ClientSecret') {
        $settings += "$key=$($values[$key])"
    }
    return $settings -join [Environment]::NewLine
}
