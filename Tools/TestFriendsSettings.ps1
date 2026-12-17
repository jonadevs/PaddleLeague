# Exercise the private packaging filter using synthetic credentials only.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot 'Packaging\Friends.ps1')

$file = [IO.Path]::GetTempFileName()
$fields = @('[Epic]', ('ProductId=' + ('1' * 32)), ('SandboxId=' + ('2' * 32)),
    ('DeploymentId=' + ('3' * 32)), ('ClientId=' + ('4' * 32)), ('ClientSecret=' + ('5' * 43)))
$profileText = $fields -join [Environment]::NewLine
$approval = "[PrivatePlaytest]`nFriendsClientId=$('4' * 32)"

function Assert-Rejected([string]$InputText) {
    [IO.File]::WriteAllText($file, $InputText)
    try { $null = Read-FriendsSettings $file }
    catch { return }
    throw 'Invalid or unapproved client was accepted.'
}

try {
    Assert-Rejected $profileText
    Assert-Rejected "$profileText`n$approval-changed"
    Assert-Rejected "$profileText`nClientSecret=$('6' * 43)`n$approval"
    Assert-Rejected ($profileText.Replace('5' * 43, '<secret>') + "`n$approval")
    Assert-Rejected ($profileText.Replace('ClientSecret=', 'Other=') + "`n$approval")
    [IO.File]::WriteAllText($file, "$profileText`nOther=private`n$approval`n[Other]`nClientId=private")
    if ((Read-FriendsSettings $file) -cne $profileText) { throw 'Expected only the five Epic fields.' }
    Write-Host 'Friends configuration checks passed.'
} finally {
    Remove-Item -LiteralPath $file
}
