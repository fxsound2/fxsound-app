<#
.SYNOPSIS
    Tags the release commit and creates the draft beta release on GitHub.
.DESCRIPTION
    Prints the plan and changes nothing unless -Execute is given. Safe to run
    again after a failure: finished steps are skipped.

    GitHub releases are attached to tags by name, and the published beta is
    attached to "beta" (the stable one to "latest"). So before a tag moves, the
    release attached to it is re-attached to its own v<version> tag. Otherwise
    the old release would point at the new commit, and the new draft could not
    be published because "beta" would be taken.
.PARAMETER Latest
    Also move "latest" to this already released version. Installed copies of
    FxSound read their updates from the "latest" tag, so this starts the update
    for all users at once.
.PARAMETER Execute
    Carry out the plan.
#>
param(
    [Parameter(Mandatory)][string]$Version,
    [string]$Latest,
    [switch]$Execute
)
. (Join-Path $PSScriptRoot 'Common.ps1')
Assert-Version $Version
if ($Latest) {
    Assert-Version $Latest
    if ($Latest -eq $Version) { throw "$Version is being released as a beta; move 'latest' to it in a later run, once it is published" }
}
$repo = 'fxsound2/fxsound-app'
$api = "repos/$repo/releases"
$vTag = "v$Version"

function Invoke-Gh {
    $out = & gh @args
    if ($LASTEXITCODE -ne 0) { throw "gh $($args -join ' ') failed ($LASTEXITCODE)" }
    $out
}

function Invoke-Step([string]$Text, [scriptblock]$Action) {
    if ($Execute) { Write-Host "  do    $Text"; & $Action }
    else { Write-Host "  plan  $Text" }
}

# Tag name -> commit. Annotated tags list a second "^{}" line with the commit;
# it comes last and wins. $tagRefs keeps what the ref itself holds, for the lease.
$tagRefs = @{}
function Get-RemoteTags {
    $tags = @{}
    foreach ($line in (Invoke-Git ls-remote --tags origin)) {
        $sha, $ref = $line -split '\s+', 2
        $name = $ref.Replace('refs/tags/', '')
        if (-not $name.EndsWith('^{}')) { $tagRefs[$name] = $sha }
        $tags[$name.Replace('^{}', '')] = $sha
    }
    $tags
}

function Move-Tag([string]$Tag, [string]$Commit) {
    if ($tags[$Tag] -eq $Commit) { Write-Ok "$Tag is already at $($Commit.Substring(0, 9))"; return }
    $old = $tags[$Tag]
    $from = if ($old) { $old.Substring(0, 9) } else { 'nowhere' }
    Invoke-Step "move tag $Tag from $from to $($Commit.Substring(0, 9))" {
        # The lease makes the push fail if someone else moved the tag meanwhile.
        $null = Invoke-Git push --quiet "--force-with-lease=refs/tags/${Tag}:$($tagRefs[$Tag])" origin "${Commit}:refs/tags/$Tag"
        $null = Invoke-Git tag -f $Tag $Commit
    }
}

# Re-attaches the release on a moving tag to its own version tag.
function Move-ReleaseOffTag([string]$Tag, [string]$NewVersion) {
    $release = $releases | Where-Object { $_.tag_name -eq $Tag -and -not $_.draft } | Select-Object -First 1
    if (-not $release) { Write-Ok "no published release is attached to $Tag"; return }
    if ($release.name -notmatch '(\d+(?:\.\d+){3})') { throw "can't tell the version of the release on '$Tag' from its title '$($release.name)'" }
    $old = $Matches[1]
    if ($old -eq $NewVersion) { Write-Ok "$Tag release is already $NewVersion"; return }
    if (-not $tags["v$old"]) { throw "release '$($release.name)' needs tag v$old, which is not on the remote" }
    Invoke-Step "attach release '$($release.name)' to v$old instead of $Tag" {
        $null = Invoke-Gh api -X PATCH "$api/$($release.id)" -f "tag_name=v$old"
        $release.tag_name = "v$old"
    }
    if (-not $Execute) { $release.tag_name = "v$old" }   # so later steps plan from the right state
}

# The published release of a version: on its own tag, or on a moving tag with the version in its title.
function Find-Release([string]$OfVersion) {
    $releases | Where-Object {
        -not $_.draft -and ($_.tag_name -eq "v$OfVersion" -or
            ($_.tag_name -in 'beta', 'latest' -and $_.name -match "\b$([regex]::Escape($OfVersion))\b"))
    } | Select-Object -First 1
}

# Checks the feeds and installers stored in a commit.
function Test-CommittedFeeds([string]$Commit, [string]$ForVersion, [switch]$UrlIsWarning) {
    $temp = Join-Path ([IO.Path]::GetTempPath()) "fxsound-release-$PID"
    New-Item -ItemType Directory -Force -Path $temp | Out-Null
    try {
        foreach ($i in $InstallerInfo) {
            $exe = Join-Path $temp (Split-Path $i.Exe -Leaf)
            # cmd redirects bytes unchanged; PowerShell would re-encode them.
            & cmd /c "git -C `"$RepoRoot`" cat-file blob ${Commit}:$($i.Exe) > `"$exe`""
            if ($LASTEXITCODE -ne 0) { throw "can't read $($i.Exe) from $Commit" }
            Test-Feed $i (ConvertFrom-Feed (Invoke-Git show "${Commit}:$($i.Feed)")) $exe $ForVersion -UrlIsWarning:$UrlIsWarning
        }
    }
    finally { Remove-Item $temp -Recurse -Force }
}

# --- Checks -----------------------------------------------------------------

$head = Invoke-Git rev-parse HEAD
Write-Host "Release commit $($head.Substring(0, 9)) $(Invoke-Git log -1 --format=%s)"
$dirty = @(Invoke-Git status --porcelain --untracked-files=no)
Test-That ($dirty.Count -eq 0) 'nothing uncommitted' "uncommitted changes:`n          $($dirty -join "`n          ")"
$remoteHead = "$(Invoke-Git ls-remote origin refs/heads/release/windows)".Split("`t")[0]
Test-That ($remoteHead -eq $head) 'pushed to release/windows' 'HEAD is not the tip of release/windows on GitHub; push it first'

$tags = Get-RemoteTags
Test-That (-not $tags[$vTag] -or $tags[$vTag] -eq $head) "$vTag can be used" "$vTag is already on another commit"
Test-CommittedFeeds $head $Version

if ($Latest) {
    $latestCommit = $tags["v$Latest"]
    if (-not $latestCommit) { Write-Bad "v$Latest is not on the remote" }
    else {
        Write-Host "Update feeds in v$Latest, which all users would get"
        if (-not (Test-Git cat-file -e "${latestCommit}^{commit}")) { throw "v$Latest is not in this clone; run: git fetch origin tag v$Latest" }
        Test-CommittedFeeds $latestCommit $Latest -UrlIsWarning
    }
}

$notesFile = Join-Path $RepoRoot 'bin\logs\release-notes.md'
& (Join-Path $PSScriptRoot 'New-ReleaseNotes.ps1') -Version $Version -OutFile $notesFile

# Drafts are only listed for users with push access, so check that first.
$canPush = Invoke-Gh api "repos/$repo" --jq '.permissions.push'
Test-That ($canPush -eq 'true') 'gh can create releases' 'the gh login has no push access to the repository'
$releases = (Invoke-Gh api "$api`?per_page=100") -join "`n" | ConvertFrom-Json
$title = "Version $Version (Beta)"
if ($Latest -and -not (Find-Release $Latest)) {
    Write-Bad "there is no published GitHub release for $Latest"
}
if ($script:Problems -gt 0) { Write-Host "`nNothing was changed."; Exit-WithResult "Publish $Version" }

# --- Plan / execute ---------------------------------------------------------

Write-Host "`n$(if ($Execute) { 'Publishing' } else { 'Plan (run again with -Execute to carry it out)' })"

Move-Tag $vTag $head
Move-ReleaseOffTag 'beta' $Version
Move-Tag 'beta' $head

if ($Latest) {
    Move-ReleaseOffTag 'latest' $Latest
    Move-Tag 'latest' $latestCommit
    $release = Find-Release $Latest
    if ($release.tag_name -eq 'latest' -and -not $release.prerelease) { Write-Ok "release $Latest is already on latest" }
    else {
        Invoke-Step "attach release '$($release.name)' to latest, title 'Version $Latest', marked Latest" {
            $null = Invoke-Gh api -X PATCH "$api/$($release.id)" -f 'tag_name=latest' -f "name=Version $Latest" `
                -F 'prerelease=false' -f 'make_latest=true'
        }
    }
}

if ($releases | Where-Object { $_.name -eq $title }) { Write-Ok "release '$title' already exists; not creating another" }
else {
    Invoke-Step "create draft pre-release '$title' on tag beta with both installers" {
        Invoke-Gh release create beta --repo $repo --draft --prerelease --verify-tag --title $title --notes-file $notesFile `
            (Join-Path $RepoRoot $InstallerInfo[0].Exe) (Join-Path $RepoRoot $InstallerInfo[1].Exe)
    }
}
Exit-WithResult $(if ($Execute) { "Publish $Version" } else { "Plan for $Version" })
