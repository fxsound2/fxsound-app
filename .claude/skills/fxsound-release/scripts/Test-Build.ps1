<#
.SYNOPSIS
    Checks the binaries in bin\ that go into the installers. Changes nothing.
#>
param([Parameter(Mandatory)][string]$Version)
. (Join-Path $PSScriptRoot 'Common.ps1')
Assert-Version $Version

foreach ($b in @(
        @{ Dir = 'bin\x64';      Machine = 'x64' }
        @{ Dir = 'bin\arm64';    Machine = 'arm64' }
        @{ Dir = 'bin\x64\Win7'; Machine = 'x64' }
        @{ Dir = 'bin\x86\Win7'; Machine = 'x86' })) {
    Write-Host $b.Dir
    $exe = Join-Path $RepoRoot "$($b.Dir)\FxSound.exe"
    $pdb = Join-Path $RepoRoot "$($b.Dir)\FxSound.pdb"
    if (-not (Test-Path $exe)) { Write-Bad 'FxSound.exe is missing'; continue }
    if (-not (Test-Path $pdb)) { Write-Bad 'FxSound.pdb is missing'; continue }

    $fileVersion = (Get-Item $exe).VersionInfo.FileVersion
    Test-That ($fileVersion -eq $Version) "FxSound.exe is $Version" "FxSound.exe is version '$fileVersion'"
    $machine = Get-PeMachine $exe
    Test-That ($machine -eq $b.Machine) "FxSound.exe is $machine" "FxSound.exe is $machine, expected $($b.Machine)"
    Test-That (Test-PdbMatch $exe $pdb) 'FxSound.pdb matches FxSound.exe' 'FxSound.pdb is from a different build than FxSound.exe'

    # GitHub rejects files over 100 MB.
    $mb = [math]::Round((Get-Item $pdb).Length / 1MB)
    if ($mb -ge 100) { Write-Bad "FxSound.pdb is $mb MB; GitHub rejects files of 100 MB or more" }
    elseif ($mb -ge 90) { Write-Warn "FxSound.pdb is $mb MB, close to GitHub's 100 MB limit" }
}

Write-Host 'Other files the installers need'
foreach ($f in @(
        @('bin\x64\fxmcp.exe', 'x64'), @('bin\arm64\fxmcp.exe', 'arm64'),
        @('bin\x64\fxdiag.exe', 'x64'), @('bin\x86\fxdiag.exe', 'x86'), @('bin\arm64\fxdiag.exe', 'arm64'))) {
    $path = Join-Path $RepoRoot $f[0]
    $machine = if (Test-Path $path) { Get-PeMachine $path } else { 'missing' }
    Test-That ($machine -eq $f[1]) $f[0] "$($f[0]) is $machine, expected $($f[1])"
}
Test-That (Test-Path (Join-Path $RepoRoot 'bin\fxmcp.mcpb')) 'bin\fxmcp.mcpb' 'bin\fxmcp.mcpb is missing'

Write-Host 'Sources'
$stamp = Join-Path $RepoRoot 'bin\logs\built-commit.txt'
if (Test-Path $stamp) {
    $commit = (Get-Content $stamp -Raw).Trim()
    # The MCP build refreshes docsdata from docs/COMMAND_LINE_OPTIONS.md, which is checked instead.
    $sources = 'fxsound', 'fxsound-win7', 'audiopassthru', 'dsp', 'fxmcp', 'docs/COMMAND_LINE_OPTIONS.md', 'Resources',
        ':(exclude)fxmcp/internal/mcpserver/docsdata'
    Test-That (Test-Git diff --quiet $commit '--' @sources) "unchanged since the build at $($commit.Substring(0, 9))" `
        "sources changed since the build at $($commit.Substring(0, 9)):`n          $((Invoke-Git diff --name-only $commit '--' @sources) -join "`n          ")"
}
else { Write-Bad 'no record of a complete build; run Build-Release.ps1 for all targets' }

Exit-WithResult "Binaries $Version"
