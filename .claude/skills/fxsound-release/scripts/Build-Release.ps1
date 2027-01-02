<#
.SYNOPSIS
    Builds the FxSound release binaries into bin\.
.DESCRIPTION
    Rebuilds x64, ARM64, Windows 7 x64 and Windows 7 Win32 (which is the Win32
    release: the main solution does not build the app for Win32), plus the MCP
    server for x64 and ARM64. Logs go to bin\logs.

    Two lanes run side by side. x64 and Windows 7 x64 share a lane because they
    write the same lib\Release-x64 files.
.PARAMETER Targets
    Build only some of: x64, arm64, win7-x64, win7-x86, mcp.
.PARAMETER DfxInstall
    Also rebuild the installer helper (x86 and ARM64) into Installer\Apps.
#>
param(
    [Parameter(Mandatory)][string]$Version,
    [string[]]$Targets = @('x64', 'arm64', 'win7-x64', 'win7-x86', 'mcp'),
    [switch]$DfxInstall
)
. (Join-Path $PSScriptRoot 'Common.ps1')
Assert-Version $Version
$Targets = @($Targets -split ',' | ForEach-Object { $_.Trim() })

& (Join-Path $PSScriptRoot 'Test-Version.ps1') -Version $Version -Scope Project
if ($LASTEXITCODE -ne 0) { exit 1 }

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -version '[18,19)' -products '*' -latest -find 'MSBuild\Current\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild from Visual Studio 2026 not found' }

$logDir = Join-Path $RepoRoot 'bin\logs'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
# Written again only after a complete build, so a failed or partial one leaves no record.
$stamp = Join-Path $logDir 'built-commit.txt'
Remove-Item $stamp -ErrorAction SilentlyContinue

$solutions = @{
    'x64'        = @('fxsound\Project\FxSound.sln', 'x64')
    'win7-x64'   = @('fxsound-win7\ProjectWin7\FxSound.sln', 'x64')
    'arm64'      = @('fxsound\Project\FxSound.sln', 'ARM64')
    'win7-x86'   = @('fxsound-win7\ProjectWin7\FxSound.sln', 'Win32')
    'dfx-x86'    = @('Installer\DfxInstall\DfxInstall\DfxInstall.vcxproj', 'Win32')
    'dfx-arm64'  = @('Installer\DfxInstall\DfxInstall\DfxInstall.vcxproj', 'ARM64')
}
$lanes = @(
    @{ Queue = [Collections.Queue]@(@('x64', 'win7-x64') | Where-Object { $Targets -contains $_ }); Job = $null }
    @{ Queue = [Collections.Queue]@(@('arm64', 'win7-x86') | Where-Object { $Targets -contains $_ }); Job = $null }
)
if ($DfxInstall) { $lanes[1].Queue.Enqueue('dfx-x86'); $lanes[1].Queue.Enqueue('dfx-arm64') }

# Half the cores per lane keeps the two lanes from fighting over the CPU.
$cores = [math]::Max(1, [int]([Environment]::ProcessorCount / 2))
$failed = @()
Write-Host "`nBuilding (logs in $logDir)"
do {
    foreach ($lane in $lanes) {
        if ($lane.Job -and $lane.Job.Process.HasExited) {
            $seconds = [int]((Get-Date) - $lane.Job.Started).TotalSeconds
            if ($lane.Job.Process.ExitCode -eq 0) { Write-Ok "$($lane.Job.Name) (${seconds}s)" }
            else { Write-Bad "$($lane.Job.Name) (${seconds}s), see $($lane.Job.Log)"; $failed += $lane.Job }
            $lane.Job = $null
        }
        if (-not $lane.Job -and $lane.Queue.Count -gt 0) {
            $name = $lane.Queue.Dequeue()
            $project, $platform = $solutions[$name]
            $log = Join-Path $logDir "$name.log"
            $arguments = "`"$(Join-Path $RepoRoot $project)`" /t:Rebuild /p:Configuration=Release /p:Platform=$platform " +
                "/p:CL_MPCount=$cores /m:2 /nr:false /nologo /v:minimal /noconlog /fl `"/flp:logfile=$log;verbosity=minimal;encoding=utf-8`""
            # DfxInstall's post-build step copies to a folder that doesn't exist in a fresh clone.
            if ($name -like 'dfx-*') { $arguments += ' /p:PostBuildEventUseInBuild=false' }
            $process = Start-Process $msbuild $arguments -PassThru -NoNewWindow
            $null = $process.Handle   # keeps ExitCode available after the process ends
            $lane.Job = @{ Name = $name; Process = $process; Started = Get-Date; Log = $log }
        }
    }
    Start-Sleep -Milliseconds 500
} while ($lanes | Where-Object { $_.Job -or $_.Queue.Count -gt 0 })

foreach ($job in $failed) {
    Write-Host "`n$($job.Name) errors:"
    Select-String -Path $job.Log -Pattern '(error|fatal)[^:]*\b[A-Z]+\d+\s*:' | Select-Object -First 8 | ForEach-Object { Write-Host "  $($_.Line.Trim())" }
}

if ($DfxInstall -and -not $failed) {
    Write-Host "`nCopying DfxInstall.dll"
    foreach ($c in @(@('Win32', 'x86', 'Version14'), @('ARM64', 'arm64', 'arm64'))) {
        # The output folder depends on the project's settings, so find the DLL just built.
        $dll = Get-ChildItem (Join-Path $RepoRoot 'Installer\DfxInstall') -Recurse -Filter DfxInstall.dll |
            Where-Object { (Get-PeMachine $_.FullName) -eq $c[1] } | Sort-Object LastWriteTime | Select-Object -Last 1
        if ($dll) { Copy-Item $dll.FullName (Join-Path $RepoRoot "Installer\Apps\$($c[2])\DfxInstall.dll"); Write-Ok "$($c[1]) from $($dll.FullName)" }
        else { Write-Bad "no $($c[1]) DfxInstall.dll was built" }
    }
}

if ($Targets -contains 'mcp') {
    Write-Host "`nMCP server"
    $log = Join-Path $logDir 'mcp.log'
    # Runs in its own process so its output can be logged and its exit code read.
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $RepoRoot 'fxmcp\build.ps1') -Platforms 'x64,arm64' -Mcpb | Out-File $log -Encoding utf8
    Test-That ($LASTEXITCODE -eq 0) 'x64, arm64 and fxmcp.mcpb' "MCP server build failed, see $log"
}

# Lets Test-Build.ps1 tell whether the sources changed after the build.
if ($script:Problems -eq 0 -and $Targets.Count -eq 5) {
    Write-Text $stamp "$(Invoke-Git rev-parse HEAD)"
}
Exit-WithResult "Build $Version"
