<#
.SYNOPSIS
    Checks that the release version is set everywhere it is stored. Changes nothing.
.PARAMETER Scope
    Project:   the Windows 10/11 and Windows 7 projects (needed before building).
    Installer: the Advanced Installer projects (needed before building installers).
#>
param(
    [Parameter(Mandatory)][string]$Version,
    [ValidateSet('Project', 'Installer', 'All')][string]$Scope = 'All'
)
. (Join-Path $PSScriptRoot 'Common.ps1')
Assert-Version $Version

# JUCE packs the version as one byte per part: 1.2.19.0 -> 0x1021300
$parts = $Version.Split('.') | ForEach-Object { [int]$_ }
$hex = '0x{0:x}' -f (($parts[0] -shl 24) + ($parts[1] -shl 16) + ($parts[2] -shl 8) + $parts[3])
$commas = $Version.Replace('.', ',')

function Test-Field([string]$File, [string]$Label, [string]$Pattern, [string]$Expected) {
    $found = [regex]::Matches((Read-Text $File), $Pattern) | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique
    if (-not $found) { Write-Bad "$File : $Label not found"; return }
    Test-That (@($found).Count -eq 1 -and $found -eq $Expected) "$File $Label = $Expected" `
        "$File : $Label is '$($found -join "', '")', expected '$Expected'"
}

if ($Scope -ne 'Installer') {
    foreach ($p in @(
            @{ Name = 'Windows 10/11'; Jucer = 'fxsound\FxSound.jucer';          Dir = 'fxsound\Project';          Juce = 'fxsound\JuceLibraryCode' }
            @{ Name = 'Windows 7';     Jucer = 'fxsound-win7\FxSoundWin7.jucer'; Dir = 'fxsound-win7\ProjectWin7'; Juce = 'fxsound-win7\JuceLibraryCode' })) {
        Write-Host "$($p.Name) project"
        Test-Field $p.Jucer 'version' '<JUCERPROJECT[^>]*?\sversion="([^"]*)"' $Version
        Test-Field "$($p.Dir)\FxSound_App.vcxproj" 'JUCE_APP_VERSION' 'JUCE_APP_VERSION=([^;<]*)' $Version
        Test-Field "$($p.Dir)\FxSound_App.vcxproj" 'JUCE_APP_VERSION_HEX' 'JUCE_APP_VERSION_HEX=([^;<]*)' $hex
        Test-Field "$($p.Dir)\resources.rc" 'FILEVERSION' '(?m)^\s*(?:FILE|PRODUCT)VERSION\s+([\d,]+)' $commas
        Test-Field "$($p.Dir)\resources.rc" 'version strings' 'VALUE "(?:File|Product)Version",\s*"([^"\\]*)' $Version
        Test-Field "$($p.Juce)\JuceHeader.h" 'versionString' 'versionString\s*=\s*"([^"]*)"' $Version
        Test-Field "$($p.Juce)\JuceHeader.h" 'versionNumber' 'versionNumber\s*=\s*(0x[0-9a-fA-F]+)' $hex
    }
}

if ($Scope -ne 'Project') {
    Write-Host 'Installer projects'
    foreach ($i in $InstallerInfo) {
        Test-Field $i.Aip 'ProductVersion' 'Property="ProductVersion" Value="([^"]*)"' $Version
        Test-Field $i.UpdateAip 'versions' 'Key="(?:Product)?Version" Value="([^"]*)"' $Version

        # Windows Installer only upgrades in place when ProductCode changes.
        $codePattern = 'Property="ProductCode" Value="([^"]*)"'
        $code = [regex]::Match((Read-Text $i.Aip), $codePattern).Groups[1].Value
        $gitPath = $i.Aip.Replace('\', '/')
        foreach ($tag in (Invoke-Git tag --list 'v*' '--sort=-v:refname' | Where-Object { $_ -ne "v$Version" } | Select-Object -First 1)) {
            $old = [regex]::Match(((Invoke-Git show "${tag}:$gitPath") -join "`n"), $codePattern).Groups[1].Value
            Test-That ($code -ne $old) "$($i.Aip) has a new ProductCode" "$($i.Aip) : ProductCode is unchanged since $tag"
        }
    }
}

Exit-WithResult "Version $Version ($Scope)"
