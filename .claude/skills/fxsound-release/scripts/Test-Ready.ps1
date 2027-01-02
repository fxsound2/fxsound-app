<#
.SYNOPSIS
    Checks the branch, working tree and tools before a release build. Changes
    nothing. Run "git fetch origin" first.
#>
param([Parameter(Mandatory)][string]$Version)
. (Join-Path $PSScriptRoot 'Common.ps1')
Assert-Version $Version

Write-Host 'Git'
$branch = Invoke-Git branch --show-current
Test-That ($branch -eq 'release/windows') 'on release/windows' "on '$branch', expected release/windows"

# Untracked files are fine; anything modified would end up in the binaries.
$dirty = @(Invoke-Git status --porcelain --untracked-files=no)
Test-That ($dirty.Count -eq 0) 'no modified tracked files' "modified tracked files:`n          $($dirty -join "`n          ")"
Test-That (Test-Git merge-base --is-ancestor origin/develop/windows HEAD) 'develop/windows is merged' `
    'origin/develop/windows is not merged into this branch'
Test-That (Test-Git merge-base --is-ancestor origin/release/windows HEAD) 'up to date with origin/release/windows' `
    'origin/release/windows has commits that are not in this branch'

# Ask the remote: local copies of the moving tags (beta, latest) go stale.
$tags = @(Invoke-Git ls-remote --tags --refs origin 'v*' | ForEach-Object { ($_ -split 'refs/tags/')[1] })
Test-That ($tags -notcontains "v$Version") "tag v$Version is free" "tag v$Version already exists on the remote"
$newest = $tags | Where-Object { $_ -match '^v\d+(\.\d+){3}$' } | ForEach-Object { [version]$_.Substring(1) } | Sort-Object | Select-Object -Last 1
Test-That ([version]$Version -gt $newest) "newer than $newest" "$Version is not newer than the last tag, v$newest"

Write-Host 'Prebuilt files that ship in the installer but are not built by the normal steps'
foreach ($p in @(
        @{ Source = 'Installer/DfxInstall/DfxInstall'; Built = @('Installer/Apps/Version14/DfxInstall.dll', 'Installer/Apps/arm64/DfxInstall.dll') }
        @{ Source = 'fxdiag'; Built = @('bin/x64/fxdiag.exe', 'bin/x86/fxdiag.exe', 'bin/arm64/fxdiag.exe') })) {
    $sourceCommit = Invoke-Git log -1 --format=%H '--' $p.Source
    foreach ($file in $p.Built) {
        $builtCommit = Invoke-Git log -1 --format=%H '--' $file
        Test-That (Test-Git merge-base --is-ancestor $sourceCommit $builtCommit) "$file" `
            "$file is older than its source ($($p.Source), last changed in $($sourceCommit.Substring(0, 9)))"
    }
}

Write-Host 'Tools'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = if (Test-Path $vswhere) { & $vswhere -version '[18,19)' -products '*' -latest -property installationPath }
Test-That ([bool]$vs) "Visual Studio 2026 at $vs" 'Visual Studio 2026 not found'
# Folder of the C++ tools a project resolves to, if it has libraries for that CPU.
function Get-Toolset([string]$Project, [string]$Platform, [string]$Lib) {
    if (-not $vs) { return }
    $dir = & "$vs\MSBuild\Current\Bin\MSBuild.exe" (Join-Path $RepoRoot $Project) `
        /p:Configuration=Release /p:Platform=$Platform /getProperty:VCToolsInstallDir /nologo
    if ($dir -and (Test-Path (Join-Path "$dir".Trim() "lib\$Lib"))) { "$dir".Trim() }
}
foreach ($t in @(
        @('fxsound\Project\FxSound_App.vcxproj', 'x64', 'x64'), @('fxsound\Project\FxSound_App.vcxproj', 'ARM64', 'arm64'),
        @('fxsound-win7\ProjectWin7\FxSound_App.vcxproj', 'x64', 'x64'), @('fxsound-win7\ProjectWin7\FxSound_App.vcxproj', 'Win32', 'x86'))) {
    $dir = Get-Toolset @t
    Test-That ([bool]$dir) "$($t[0]) $($t[1]) tools: $dir" "C++ tools for $($t[0]) $($t[1]) not found"
}
# DfxInstall and fxdiag still use v143, from Visual Studio 2022. They are rarely rebuilt.
if (-not (Get-Toolset 'Installer\DfxInstall\DfxInstall\DfxInstall.vcxproj' 'Win32' 'x86')) {
    Write-Warn 'v143 C++ tools (Visual Studio 2022) not found; needed only to rebuild DfxInstall or fxdiag'
}
foreach ($tool in 'go', 'gh', 'mcpb') {
    Test-That ([bool](Get-Command $tool -ErrorAction SilentlyContinue)) $tool "$tool not found on PATH"
}

foreach ($p in @(
        @{ Project = 'fxsound\Project\FxSound_App.vcxproj';          Juce = 'fxsound\JuceLibraryCode';      Major = '[89]'; Want = 'JUCE 8 or 9' }
        @{ Project = 'fxsound-win7\ProjectWin7\FxSound_App.vcxproj'; Juce = 'fxsound-win7\JuceLibraryCode'; Major = '6';    Want = 'JUCE 6.1.6' })) {
    $modules = [regex]::Match((Read-Text $p.Project), 'JuceLibraryCode;([^;]*modules);').Groups[1].Value
    $header = Join-Path $modules 'juce_core\system\juce_StandardHeader.h'
    $found = if (Test-Path $header) {
        ([regex]::Matches([IO.File]::ReadAllText($header), 'define JUCE_(?:MAJOR_VERSION|MINOR_VERSION|BUILDNUMBER)\s+(\d+)') |
            ForEach-Object { $_.Groups[1].Value }) -join '.'
    }
    Test-That ($found -match "^$($p.Major)\.") "$($p.Project) uses JUCE $found" "$($p.Project) needs $($p.Want) at $modules (found '$found')"
    # Projucer writes its version as 0xMMmmpp, e.g. 0x90007 or 0x60106.
    $projucer = [regex]::Match((Read-Text "$($p.Juce)\AppConfig.h"), 'JUCE_PROJUCER_VERSION 0x(\w+?)\w{4}\b').Groups[1].Value
    Test-That ($projucer -match "^$($p.Major)$") "$($p.Juce) is from Projucer $projucer" `
        "$($p.Juce) was exported by Projucer $projucer, needs $($p.Want)"
}

Exit-WithResult 'Ready to build'
