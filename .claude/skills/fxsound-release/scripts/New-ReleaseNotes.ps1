<#
.SYNOPSIS
    Writes the GitHub release notes from release\changelog.txt: this version in
    full, older versions inside a collapsed "Read more" section.
#>
param(
    [Parameter(Mandatory)][string]$Version,
    [string]$OutFile
)
. (Join-Path $PSScriptRoot 'Common.ps1')
Assert-Version $Version
if (-not $OutFile) { $OutFile = Join-Path $RepoRoot 'bin\logs\release-notes.md' }

$sections = @()
foreach ($line in ((Read-Text 'release\changelog.txt') -split '\r?\n')) {
    if ($line -match '^version\s+(\S+)\s*$') { $sections += @{ Version = $Matches[1]; Lines = @() } }
    elseif ($sections.Count -gt 0 -and $line -notmatch '^-{4,}\s*$') { $sections[-1].Lines += $line.TrimEnd() }
}
if ($sections.Count -lt 2) { throw 'release\changelog.txt has fewer than two versions' }
if ($sections[0].Version -ne $Version) { throw "the first entry in release\changelog.txt is $($sections[0].Version), expected $Version" }

function Format-Body($Section) {
    $text = ($Section.Lines -join "`n").Trim()
    if (-not $text) { throw "version $($Section.Version) has no entries in release\changelog.txt" }
    # Code formatting for --options and <settings>; GitHub would drop <settings> as HTML.
    [regex]::Replace($text, '(?<![`\w-])(--[a-z]\w*|</?[a-zA-Z_]\w*>)(?!`)', '`$1`')
}

$dash = [char]0x2014
$out = @("Version $($sections[0].Version)", '----------------', (Format-Body $sections[0]), '',
    '<details>',
    "<summary><strong>Read more</strong> $dash older releases (v$($sections[1].Version) and earlier)</summary>", '')
foreach ($s in $sections[1..($sections.Count - 1)]) {
    $out += "## Version $($s.Version)", '', (Format-Body $s), ''
}
$out += '</details>'

$notes = ($out -join "`n") + "`n"
if ($notes.Length -gt 125000) { throw "release notes are $($notes.Length) characters; GitHub allows 125000" }
New-Item -ItemType Directory -Force -Path (Split-Path $OutFile -Parent) | Out-Null
Write-Text $OutFile $notes
Write-Host "Wrote $OutFile ($($sections.Count) versions, $($notes.Length) characters)"
