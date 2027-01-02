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
# The Windows 7 projects use v143, which comes from Visual Studio 2022 when 2026 doesn't have it.
$v143 = if ($vs) {
    & "$vs\MSBuild\Current\Bin\MSBuild.exe" (Join-Path $RepoRoot 'fxsound\ProjectWin7\FxSound_App.vcxproj') `
        /p:Configuration=Release /p:Platform=x64 /getProperty:VCToolsInstallDir /nologo
}
Test-That ($v143 -and (Test-Path "$v143".Trim())) "v143 toolset at $v143" 'v143 toolset (Visual Studio 2022 C++ tools) not found'
foreach ($tool in 'go', 'gh', 'mcpb') {
    Test-That ([bool](Get-Command $tool -ErrorAction SilentlyContinue)) $tool "$tool not found on PATH"
}

foreach ($p in @(
        @{ Project = 'fxsound\Project\FxSound_App.vcxproj';     Major = '[89]'; Want = 'JUCE 8 or 9' }
        @{ Project = 'fxsound\ProjectWin7\FxSound_App.vcxproj'; Major = '6';    Want = 'JUCE 6.1.6' })) {
    $modules = [regex]::Match((Read-Text $p.Project), 'JuceLibraryCode;([^;]*modules);').Groups[1].Value
    $header = Join-Path $modules 'juce_core\system\juce_StandardHeader.h'
    $found = if (Test-Path $header) {
        ([regex]::Matches([IO.File]::ReadAllText($header), 'define JUCE_(?:MAJOR_VERSION|MINOR_VERSION|BUILDNUMBER)\s+(\d+)') |
            ForEach-Object { $_.Groups[1].Value }) -join '.'
    }
    Test-That ($found -match "^$($p.Major)\.") "$($p.Project) uses JUCE $found" "$($p.Project) needs $($p.Want) at $modules (found '$found')"
}
Test-That ((Read-Text 'fxsound\JuceLibraryCode\AppConfig.h') -notmatch 'JUCE_PROJUCER_VERSION 0x6') `
    'JuceLibraryCode was exported from FxSound.jucer' 'JuceLibraryCode was exported by JUCE 6; re-export FxSound.jucer'

Exit-WithResult 'Ready to build'
