<#
.SYNOPSIS
    Runs the FxSound UI tests, all of them or only those for some areas.
.EXAMPLE
    .\run-tests.ps1                    # all tests
.EXAMPLE
    .\run-tests.ps1 Settings,Export    # only the Settings dialog and Export dialog tests
.PARAMETER Area
    One or more of: Main, MiniMode, Settings, Import, Export, All (the default).
#>
param(
    [string[]] $Area = @("All")
)

# "Settings,Export" arrives as one string when the script is run with powershell -File
$valid = @("All", "Main", "MiniMode", "Settings", "Import", "Export")
$Area = @($Area | ForEach-Object { $_ -split "," } | ForEach-Object { $_.Trim() } | Where-Object { $_ })
foreach ($name in $Area) {
    if ($valid -notcontains $name) {
        Write-Error "Unknown area '$name'. Use one or more of: $($valid -join ', ')"
        exit 1
    }
}

$arguments = @("test", $PSScriptRoot)
if ($Area -notcontains "All") {
    # xUnit trait filter: Area=Main|Area=Settings
    $arguments += @("--filter", (($Area | ForEach-Object { "Area=$_" }) -join "|"))
}
& dotnet @arguments
exit $LASTEXITCODE
