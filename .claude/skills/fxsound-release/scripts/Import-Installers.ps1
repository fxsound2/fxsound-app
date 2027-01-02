<#
.SYNOPSIS
    Copies the signed installers into release\ and writes both updates.txt feeds.
.DESCRIPTION
    Checks each installer (version, signature, newer than the binaries) before
    copying anything. The feeds are written from Installer\fxsound_update*.aip
    with the size and hashes of the copied installer. Advanced Installer writes
    both feeds to the same Installer\Output\updates.txt, which is how v1.2.18.0
    shipped the ARM64 feed as release\updates.txt.
.PARAMETER X64, Arm64
    The installers, if they are not in Installer\Output.
#>
param(
    [Parameter(Mandatory)][string]$Version,
    [string]$X64,
    [string]$Arm64
)
. (Join-Path $PSScriptRoot 'Common.ps1')
Assert-Version $Version

$sources = @{}
foreach ($i in $InstallerInfo) {
    $given = if ($i.Arch -eq 'x64') { $X64 } else { $Arm64 }
    $path = if ($given) { $given } else { Join-Path $RepoRoot $i.Output }
    Write-Host "$($i.Arch): $path"
    if (-not (Test-Path $path)) { Write-Bad 'not found'; continue }
    $sources[$i.Arch] = (Resolve-Path $path).Path

    $file = Get-Item $path
    $productVersion = "$($file.VersionInfo.ProductVersion)".Trim()
    Test-That ($productVersion -eq $Version) "version $Version" "version is '$productVersion', expected $Version"

    $signature = Get-AuthenticodeSignature $path
    Test-That ($signature.Status -eq 'Valid' -and $signature.SignerCertificate.Subject -match 'FxSound, LLC') `
        'signed by FxSound, LLC' "signature is $($signature.Status), signer '$($signature.SignerCertificate.Subject)'"
    Test-That ([bool]$signature.TimeStamperCertificate) 'timestamped' 'signature has no timestamp'

    $binaries = if ($i.Arch -eq 'x64') { 'bin\x64\FxSound.exe', 'bin\x64\Win7\FxSound.exe', 'bin\x86\Win7\FxSound.exe' } else { 'bin\arm64\FxSound.exe' }
    foreach ($b in $binaries) {
        $binary = Get-Item (Join-Path $RepoRoot $b) -ErrorAction SilentlyContinue
        Test-That ($binary -and $file.LastWriteTime -gt $binary.LastWriteTime) "newer than $b" "$b is missing or newer than the installer"
    }

    $mb = [math]::Round($file.Length / 1MB)
    if ($mb -ge 100) { Write-Bad "$mb MB; GitHub rejects files of 100 MB or more" }
}
if ($script:Problems -gt 0) { Write-Host "`nNothing was copied."; Exit-WithResult "Installers $Version" }

foreach ($i in $InstallerInfo) {
    $exe = Join-Path $RepoRoot $i.Exe
    Copy-Item $sources[$i.Arch] $exe

    $values = [ordered]@{}
    foreach ($row in [regex]::Matches((Read-Text $i.UpdateAip), '<ROW Section="Update" Key="([^"]+)" Value="([^"]*)"')) {
        $values[$row.Groups[1].Value] = [Net.WebUtility]::HtmlDecode($row.Groups[2].Value)
    }
    $values['ProductVersion'] = $Version
    $values['Version'] = $Version
    $values['Size'] = (Get-Item $exe).Length
    $values['SHA256'] = (Get-FileHash $exe -Algorithm SHA256).Hash
    $values['MD5'] = (Get-FileHash $exe -Algorithm MD5).Hash.ToLower()

    $lines = @(';aiu;', '', '[Update]') + @($values.Keys | ForEach-Object { "$_ = $($values[$_])" })
    Write-Text (Join-Path $RepoRoot $i.Feed) (($lines -join "`r`n") + "`r`n")

    Write-Host $i.Feed
    Test-Feed $i (ConvertFrom-Feed $lines) $exe $Version
}
Exit-WithResult "Installers $Version"
