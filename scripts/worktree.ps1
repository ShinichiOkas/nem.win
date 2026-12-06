# 作業ツリー（git worktree）を、作る・一覧する・安全に片付ける標準の入口。役が作業ツリーを分けるときは、素の `git worktree add/remove` でなくこれを使う。
#   pwsh -File scripts\worktree.ps1 -New <名前> [-Branch <枝>] [-Base <基点>]    # <親>\_wt\<名前> を作る。共有物は junction で本体から渡す
#   pwsh -File scripts\worktree.ps1 -Remove <名前 または パス>                  # junction を先に外してから木を消す（リンク先の本体は残る）
#   pwsh -File scripts\worktree.ps1 -List
# 作る場所の既定は <本体の親>\_wt\<名前>（本体の木の外。`.claude\worktrees` の下は使わない）。-WtRoot で変えられる。
#
# なぜ必要か（2026-12-07 実測）: Git for Windows 2.52 の `git worktree remove --force` は、木の中の junction をたどって「リンク先の中身」まで消す
# （隔離した一時フォルダで、junction を張った作業ツリーを remove --force → リンク先が空になった）。Windows PowerShell 5.1 の Remove-Item -Recurse も同じ。
# 作業ツリーの external\webview2-sdk を本体へ junction でつないだまま素の remove を撃つと、本体の external\webview2-sdk が空になり、
# 次のビルドは JavaScript の動かない stub で組まれる。ここでは先に木の中のリンクを「リンクだけ」外し（scripts\lib\remove-nem-tree.ps1）、
# 外せなければ消さずに止める。git の remove は使わず、木を消してから `git worktree prune` で登録を消す。
# 本体（-Repo の根）と、本体の木の中にある作業ツリーでない物は消さない。
param(
    [string]$New = "",
    [string]$Remove = "",
    [switch]$List,
    [string]$Branch = "",          # -New: 作る枝の名前（既定は <名前>）。-Remove と一緒に -DeleteBranch で、統合済みの枝だけ消す
    [string]$Base = "HEAD",        # -New: 枝の基点
    [string]$WtRoot = "",          # 作業ツリーを置く親。既定 <本体の親>\_wt
    [string]$Repo = "",            # 本体の根。既定はこのスクリプトのリポジトリ（試験が隔離した小さなリポジトリを指す）
    [string[]]$Share = @("external\webview2-sdk"),   # -New: 本体から junction で渡す物（本体の根からの相対。無い物は飛ばす）
    [switch]$DeleteBranch
)
$ErrorActionPreference = "Continue"   # git の標準エラー（Preparing worktree など）を 5.1 が例外にしない。終了コードは自分で見る
if (-not $Repo) { $Repo = Split-Path $PSScriptRoot -Parent }
$Repo = [System.IO.Path]::GetFullPath($Repo).TrimEnd('\')
. (Join-Path $PSScriptRoot "lib\remove-nem-tree.ps1")
if (-not $WtRoot) { $WtRoot = Join-Path (Split-Path $Repo -Parent) "_wt" }
$WtRoot = [System.IO.Path]::GetFullPath($WtRoot).TrimEnd('\')

function Fail([string]$m) { Write-Host "[worktree] FAIL: $m"; exit 1 }
function Invoke-Git { & git -C $Repo @args 2>&1 | ForEach-Object { "$_" } }
function Same([string]$a, [string]$b) { [string]::Equals(([System.IO.Path]::GetFullPath($a).TrimEnd('\')), ([System.IO.Path]::GetFullPath($b).TrimEnd('\')), [System.StringComparison]::OrdinalIgnoreCase) }
function Get-Worktrees {
    # git worktree list --porcelain → @{ Path; Branch; Head }。パスは \ 区切りに直す
    $out = & git -C $Repo worktree list --porcelain 2>&1 | ForEach-Object { "$_" }
    $cur = $null
    foreach ($l in $out) {
        if ($l -match '^worktree (.+)$') { if ($cur) { $cur }; $cur = @{ Path = ($Matches[1] -replace '/', '\'); Branch = ""; Head = "" } }
        elseif ($l -match '^HEAD (\S+)') { $cur.Head = $Matches[1] }
        elseif ($l -match '^branch refs/heads/(.+)$') { $cur.Branch = $Matches[1] }
    }
    if ($cur) { $cur }
}

if ((@($New, $Remove) | Where-Object { $_ }).Count + [int][bool]$List -ne 1) { Fail "-New <名前>・-Remove <名前|パス>・-List のどれか 1 つだけを指す" }

if ($List) {
    foreach ($w in Get-Worktrees) {
        $links = @()
        foreach ($s in $Share) { $p = Join-Path $w.Path $s; if (Test-NemReparsePoint $p) { $links += $s } }
        "{0}  [{1}]  {2}" -f $w.Path, $w.Branch, $(if ($links) { "junction: " + ($links -join ", ") } else { "" })
    }
    exit 0
}

if ($New) {
    if ($New -notmatch '^[A-Za-z0-9][A-Za-z0-9._-]*$') { Fail "名前は英数字・.・_・- だけ: $New" }
    $path = Join-Path $WtRoot $New
    if (Test-Path -LiteralPath $path) { Fail "もう在る: $path" }
    $br = if ($Branch) { $Branch } else { $New }
    New-Item -ItemType Directory -Force -Path $WtRoot | Out-Null
    $o = Invoke-Git worktree add -b $br $path $Base
    if ($LASTEXITCODE -ne 0) { $o | Out-Host; Fail "git worktree add に失敗" }
    # submodule（external\nem.mac）は本体の物を参照して取る（ネットワークなし）
    if (Test-Path -LiteralPath (Join-Path $path ".gitmodules")) {
        $ref = Join-Path $Repo "external\nem.mac"
        $refArg = @(); if (Test-Path -LiteralPath (Join-Path $ref ".git")) { $refArg = @("--reference", $ref) }
        & git -C $path -c protocol.file.allow=always submodule update --init @refArg 2>&1 | Out-Host
        if ($LASTEXITCODE -ne 0) { Write-Host "[worktree] WARN: submodule を取れなかった（install.bat か git submodule update --init を手で）: $path" }
    }
    # 共有物は junction（本体の物へ。コピーしない）。片付けは必ず -Remove で（素の git worktree remove は junction の先まで消す）
    foreach ($s in $Share) {
        $src = Join-Path $Repo $s
        if (-not (Test-Path -LiteralPath $src)) { Write-Host "[worktree] WARN: 本体に $s が無い（install.bat で整える）。junction を張らない"; continue }
        $dst = Join-Path $path $s
        if (Test-Path -LiteralPath $dst) { Write-Host "[worktree] $s は作業ツリーに既にある。junction を張らない"; continue }
        New-Item -ItemType Directory -Force -Path (Split-Path $dst -Parent) | Out-Null
        New-Item -ItemType Junction -Path $dst -Target $src -ErrorAction Stop | Out-Null
    }
    Write-Host "[worktree] 作った: $path （枝 $br）。片付けは: pwsh -File scripts\worktree.ps1 -Remove $New"
    exit 0
}

# ---- -Remove
$target = $null
if ($Remove -match '[\\/]' -or [System.IO.Path]::IsPathRooted($Remove)) { $target = [System.IO.Path]::GetFullPath($Remove).TrimEnd('\') }
else { $target = Join-Path $WtRoot $Remove }
if (Same $target $Repo) { Fail "本体の木は消さない: $target" }
$entry = @(Get-Worktrees | Where-Object { Same $_.Path $target })
if ($entry.Count -ne 1) {
    Fail "git の作業ツリーとして登録されていない（git worktree list を見る）。登録の無い木は、この道具では消さない: $target"
}
if (-not (Test-Path -LiteralPath $target)) {
    $null = Invoke-Git worktree prune
    Write-Host "[worktree] 木は既に無い。登録だけ消した: $target"; exit 0
}
# 1. 木の中のリンクを「リンクだけ」外す。外せなければ止める（リンク先を消さない）
$left = Remove-NemLinksInTree $target
if ($left -gt 0) { Fail "リンクが $left 個外せない。リンク先を消さないよう、木ごと消さずに止めた: $target" }
# 2. 木を消す（Remove-NemTree が、もう一度リンクの有無を見てから消す）。使用中で消せなければ再試行
if (-not (Remove-NemTree $target -Retry 10 -DelayMs 500)) { Fail "木を消せなかった（開いているプロセスがある）: $target" }
$null = Invoke-Git worktree prune
if ($DeleteBranch -and $entry[0].Branch) {
    $o = Invoke-Git branch -d $entry[0].Branch    # -d は統合済みだけ消す（未統合なら残る）
    $o | ForEach-Object { Write-Host "[worktree] $_" }
}
Write-Host "[worktree] 片付けた: $target"
exit 0
