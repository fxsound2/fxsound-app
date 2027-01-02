# Shared helpers for the FxSound release scripts. Dot-source this file.
# Keep these scripts ASCII-only: Windows PowerShell 5.1 misreads UTF-8 without a BOM.

$ErrorActionPreference = 'Stop'

# .claude\skills\fxsound-release\scripts -> repository root
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
$script:Problems = 0

function Assert-Version([string]$Version) {
    if ($Version -notmatch '^\d+\.\d+\.\d+\.\d+$') {
        throw "Version must look like 1.2.19.0 (got '$Version')"
    }
}

function Write-Ok([string]$Text)   { Write-Host "  ok    $Text" }
function Write-Warn([string]$Text) { Write-Host "  WARN  $Text" -ForegroundColor Yellow }
function Write-Bad([string]$Text)  { $script:Problems++; Write-Host "  FAIL  $Text" -ForegroundColor Red }

function Test-That([bool]$Condition, [string]$Good, [string]$Bad) {
    if ($Condition) { Write-Ok $Good } else { Write-Bad $Bad }
}

function Exit-WithResult([string]$What) {
    if ($script:Problems -gt 0) {
        Write-Host "`n${What}: $($script:Problems) problem(s)" -ForegroundColor Red
        exit 1
    }
    Write-Host "`n${What}: passed" -ForegroundColor Green
    exit 0
}

# Runs git in the repository and throws if it fails. stderr is left alone:
# redirecting it in PowerShell 5.1 turns progress output into errors.
function Invoke-Git {
    $out = & git -C $RepoRoot @args
    if ($LASTEXITCODE -ne 0) { throw "git $($args -join ' ') failed ($LASTEXITCODE)" }
    $out
}

function Test-Git {
    $null = & git -C $RepoRoot @args
    $LASTEXITCODE -eq 0
}

function Read-Text([string]$RelativePath) {
    [IO.File]::ReadAllText((Join-Path $RepoRoot $RelativePath), [Text.Encoding]::UTF8)
}

function Write-Text([string]$Path, [string]$Text) {
    [IO.File]::WriteAllText($Path, $Text, (New-Object Text.UTF8Encoding($false)))
}

# x64 / x86 / arm64, read from the PE header
function Get-PeMachine([string]$Path) {
    $fs = [IO.File]::OpenRead($Path)
    try {
        $br = New-Object IO.BinaryReader($fs)
        $fs.Position = 0x3C
        $fs.Position = $br.ReadInt32() + 4
        switch ($br.ReadUInt16()) {
            0x8664  { 'x64' }
            0x014C  { 'x86' }
            0xAA64  { 'arm64' }
            default { 'unknown' }
        }
    }
    finally { $fs.Dispose() }
}

# True if the PDB was produced by the same link as the EXE. The EXE names its
# PDB by GUID ("RSDS" record) and the PDB stores the same 16 bytes.
function Test-PdbMatch([string]$Exe, [string]$Pdb) {
    $latin1 = [Text.Encoding]::GetEncoding(28591)
    $exeText = $latin1.GetString([IO.File]::ReadAllBytes($Exe))
    $pdbText = $latin1.GetString([IO.File]::ReadAllBytes($Pdb))
    $at = $exeText.IndexOf('RSDS', [StringComparison]::Ordinal)
    while ($at -ge 0) {
        if ($exeText.Substring($at + 24, 260).Split([char]0)[0] -like '*.pdb') {
            return $pdbText.IndexOf($exeText.Substring($at + 4, 16), [StringComparison]::Ordinal) -ge 0
        }
        $at = $exeText.IndexOf('RSDS', $at + 4, [StringComparison]::Ordinal)
    }
    return $false
}

$InstallerInfo = @(
    @{ Arch = 'x64';   Output = 'Installer\Output\fxsound_setup.exe';       Exe = 'release/fxsound_setup.exe'
       Feed = 'release/updates.txt';       UpdateAip = 'Installer\fxsound_update.aip';       Aip = 'Installer\fxsound.aip' }
    @{ Arch = 'arm64'; Output = 'Installer\Output\fxsound_setup.arm64.exe'; Exe = 'release/arm64/fxsound_setup.arm64.exe'
       Feed = 'release/arm64/updates.txt'; UpdateAip = 'Installer\fxsound_update.arm64.aip'; Aip = 'Installer\fxsound.arm64.aip' }
)

function ConvertFrom-Feed([string[]]$Lines) {
    $feed = @{}
    foreach ($line in $Lines) {
        if ($line -match '^\s*(\w+)\s*=\s*(.*?)\s*$') { $feed[$Matches[1]] = $Matches[2] }
    }
    $feed
}

# Checks a feed against the installer it should describe.
# -UrlIsWarning: for versions that already shipped, where the URL can't be fixed any more.
function Test-Feed($Info, [hashtable]$Feed, [string]$ExePath, [string]$Version, [switch]$UrlIsWarning) {
    $name = $Info.Feed
    $exeName = Split-Path $Info.Exe -Leaf
    Test-That ($Feed.ServerFileName -eq $exeName) "$name is the $($Info.Arch) feed" `
        "$name should describe $exeName but describes '$($Feed.ServerFileName)'"
    Test-That ($Feed.Version -eq $Version -and $Feed.ProductVersion -eq $Version) "$name version $Version" `
        "$name has Version '$($Feed.Version)', ProductVersion '$($Feed.ProductVersion)', expected $Version"
    Test-That ($Feed.Size -eq (Get-Item $ExePath).Length) "$name size" "$name Size does not match $($Info.Exe)"
    foreach ($algorithm in 'SHA256', 'MD5') {
        $hash = (Get-FileHash $ExePath -Algorithm $algorithm).Hash
        Test-That ($Feed[$algorithm] -eq $hash) "$name $algorithm" "$name $algorithm does not match $($Info.Exe)"
    }
    $expected = "https://github.com/fxsound2/fxsound-app/raw/latest/$($Info.Exe)"
    if ($Feed.URL -eq $expected) { Write-Ok "$name URL" }
    else {
        $text = "$name URL is $($Feed.URL), but the installer is served at $expected"
        if ($UrlIsWarning) { Write-Warn $text } else { Write-Bad "$text. Fix URL in $($Info.UpdateAip)" }
    }
}
