<#
.SYNOPSIS
    Checks, builds and optionally packages the FxSound MCP server.

.DESCRIPTION
    Syncs the embedded command-line docs, runs go vet and the unit tests,
    then builds fxmcp.exe for x64, x86, and arm64 into
    fxsound-app\bin\<arch>\ alongside FxSound.exe/fxdiag.exe's own build
    output (matching fxdiag.vcxproj's post-build "copy $(TargetPath)
    ..\bin\$(PlatformTarget)\" convention).

.PARAMETER Configuration
    "Release" (default, stripped via -ldflags="-s -w") or "Debug" (includes
    debug symbols, no stripping).

.PARAMETER Platforms
    Which architectures to build. Defaults to all three: x64, x86, arm64.

.PARAMETER Mcpb
    Also package the Claude Desktop extension as <OutputRoot>\fxmcp.mcpb.
    Needs the mcpb CLI (see build-mcpb.ps1).

.PARAMETER SkipTests
    Skip go vet and the unit tests.

.PARAMETER OutputRoot
    Where to put <arch>\fxmcp.exe. Defaults to fxsound-app\bin. Use another
    folder to try a build without replacing the signed binaries there.

.EXAMPLE
    .\build.ps1
    .\build.ps1 -Mcpb
    .\build.ps1 -Platforms x64,arm64 -Configuration Debug
    .\build.ps1 -OutputRoot C:\temp\fxmcp
#>
param(
    [ValidateSet("Release", "Debug")]
    [string]$Configuration = "Release",

    [string[]]$Platforms = @("x64", "x86", "arm64"),

    [switch]$Mcpb,

    [switch]$SkipTests,

    [string]$OutputRoot
)

$ErrorActionPreference = "Stop"

# GOARCH for each platform name, matching the same "x64"/"x86"/"arm64"
# folder names fxdiag.vcxproj's post-build step already copies into
# ..\bin\$(PlatformTarget)\.
$goarchByPlatform = @{
    "x64"   = "amd64"
    "x86"   = "386"
    "arm64" = "arm64"
}

# "powershell -File" (which build.cmd uses) passes "x64,arm64" as one string.
$Platforms = @($Platforms -split "," | ForEach-Object { $_.Trim() } | Where-Object { $_ })
foreach ($platform in $Platforms) {
    if (-not $goarchByPlatform.ContainsKey($platform)) {
        throw "unknown platform '$platform' (valid: x64, x86, arm64)"
    }
}

function Resolve-GoExe {
    $cmd = Get-Command go -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $candidates = @(
        "C:\Program Files\Go\bin\go.exe",
        "$env:LOCALAPPDATA\Programs\Go\bin\go.exe"
    )
    foreach ($p in $candidates) {
        if (Test-Path $p) { return $p }
    }

    throw "go.exe not found on PATH or in common install locations. Install Go or add it to PATH."
}

$goExe = Resolve-GoExe
$fxmcpRoot = $PSScriptRoot
$binRoot = if ($OutputRoot) {
    $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputRoot)
}
else {
    Join-Path (Split-Path $fxmcpRoot -Parent) "bin"
}

Write-Host "Using go: $goExe"
Write-Host "Output root: $binRoot"
Write-Host ""

# Refresh the embedded docs/COMMAND_LINE_OPTIONS.md copy before building,
# so a release build never ships stale embedded docs -- see
# internal/mcpserver/docsdata/embed.go. Scoped to that package on purpose:
# the cmd/fxmcp go:generate (goversioninfo) only needs re-running when
# versioninfo.json changes, and the .syso files it produces are checked in.
Write-Host "Running go generate (docs sync)..."
Push-Location $fxmcpRoot
try {
    & $goExe generate ./internal/mcpserver/docsdata
    if ($LASTEXITCODE -ne 0) { throw "go generate failed with exit code $LASTEXITCODE" }

    if (-not $SkipTests) {
        Write-Host "Running go vet and unit tests..."
        & $goExe vet ./...
        if ($LASTEXITCODE -ne 0) { throw "go vet failed with exit code $LASTEXITCODE" }
        # Only the unit tests: cmd/fxmcp's tests drive the real FxSound.
        & $goExe test ./internal/...
        if ($LASTEXITCODE -ne 0) { throw "unit tests failed with exit code $LASTEXITCODE" }
    }
}
finally {
    Pop-Location
}

$ldflags = if ($Configuration -eq "Release") { "-s -w" } else { "" }

$results = @()
foreach ($platform in $Platforms) {
    $goarch = $goarchByPlatform[$platform]
    $outDir = Join-Path $binRoot $platform
    $outFile = Join-Path $outDir "fxmcp.exe"

    Write-Host "Building $platform (GOARCH=$goarch, $Configuration) -> $outFile"

    New-Item -ItemType Directory -Force -Path $outDir | Out-Null

    Push-Location $fxmcpRoot
    try {
        $env:GOOS = "windows"
        $env:GOARCH = $goarch
        $env:CGO_ENABLED = "0"

        if ($ldflags) {
            & $goExe build -ldflags="$ldflags" -o $outFile ./cmd/fxmcp
        }
        else {
            & $goExe build -o $outFile ./cmd/fxmcp
        }
        $exitCode = $LASTEXITCODE
    }
    finally {
        Pop-Location
        Remove-Item Env:\GOOS -ErrorAction SilentlyContinue
        Remove-Item Env:\GOARCH -ErrorAction SilentlyContinue
        Remove-Item Env:\CGO_ENABLED -ErrorAction SilentlyContinue
    }

    if ($exitCode -ne 0) {
        throw "build failed for $platform (GOARCH=$goarch), exit code $exitCode"
    }

    $size = (Get-Item $outFile).Length
    $results += [pscustomobject]@{
        Platform = $platform
        GOARCH   = $goarch
        Output   = $outFile
        SizeKB   = [math]::Round($size / 1KB, 0)
    }
}

if ($Mcpb) {
    Write-Host ""
    & (Join-Path $fxmcpRoot "build-mcpb.ps1") -OutFile (Join-Path $binRoot "fxmcp.mcpb") -SkipBinCopy
}

Write-Host ""
Write-Host "Build complete:"
$results | Format-Table -AutoSize
