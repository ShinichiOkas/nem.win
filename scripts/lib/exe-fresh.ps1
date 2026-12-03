# 使う実行ファイル（nem.exe）が、今の作業ツリーのコアのソースから作られた物であることの確かめ（共通の部品。dot-source して使う）。
#   . (Join-Path $PSScriptRoot "lib\exe-fresh.ps1")
#   $r = Test-NemExeFresh -Exe <nem.exe> -Root <リポジトリの根>      # $r.Ok・$r.Errors（文字列の配列）・$r.Info（1 行の説明）
# 見る物（全部が合って初めて Ok）:
#   ⑴ exe が在る
#   ⑵ 版（FileVersion）が version.txt の番号と一致する（<番号>.0）
#   ⑶ コアのソース（src・include・CMakeLists.txt・cmake・js・resources）のどれの更新時刻も exe の更新時刻より新しくない
#   （補助の exe〔nem-mcp.exe・nem-agent.exe〕は版の資源が無いので -NoVersion で ⑴⑶ だけ見る）
#   ⑷ exe に入っている commit（ProductVersion の「版 (commit, 日時)」）が、未コミットの変更なし（-dirty でない）で、HEAD と違い、その間にコアのソースが変わっているなら古い
# 抜け道は置かない（-AllowStale のような指定は無い）。-Exe で別の exe を指す起動版の確かめでも、その exe が今の作業ツリーから作られた物であることが要る。
# （#115。regress.ps1 が -Exe を常に渡すので、verify.ps1 の「既定のときだけ見る」検査は一度も働かなかった）
$script:NemCorePaths = @("src", "include", "CMakeLists.txt", "cmake", "js", "resources")

function Test-NemExeFresh {
    param([Parameter(Mandatory = $true)][string]$Exe, [Parameter(Mandatory = $true)][string]$Root, [switch]$NoVersion)   # -NoVersion: 版の資源を持たない補助の exe（nem-mcp.exe・nem-agent.exe）。⑵⑷は見ず、⑴⑶だけ
    $errors = New-Object System.Collections.Generic.List[string]
    if (-not (Test-Path -LiteralPath $Exe -PathType Leaf)) {
        $errors.Add("exe が無い: $Exe")
        return [pscustomobject]@{ Ok = $false; Errors = @($errors); Info = "" }
    }
    $item = Get-Item -LiteralPath $Exe
    $want = ([System.IO.File]::ReadAllText((Join-Path $Root "version.txt"))).TrimStart([char]0xFEFF).Trim()
    $have = $item.VersionInfo.FileVersion
    if (-not $NoVersion -and $have -ne "$want.0") { $errors.Add("版が違う: $Exe は版 $have（version.txt は $want）") }
    $product = [string]$item.VersionInfo.ProductVersion
    $commit = ""; $built = ""; $dirty = $false
    if ($product -match '\(([0-9a-f]+|unknown)(-dirty)?, ([0-9-]+ [0-9:]+)\)') { $commit = $Matches[1]; $dirty = [bool]$Matches[2]; $built = $Matches[3] }
    # ⑶ ソースの更新時刻（git の追跡の有無に依らず、置き場を全部見る）
    $t0 = $item.LastWriteTimeUtc
    $newest = $null
    foreach ($p in $script:NemCorePaths) {
        $full = Join-Path $Root $p
        if (-not (Test-Path -LiteralPath $full)) { continue }
        $files = if ((Get-Item -LiteralPath $full).PSIsContainer) { @(Get-ChildItem -LiteralPath $full -Recurse -File -Force -ErrorAction SilentlyContinue) } else { @(Get-Item -LiteralPath $full) }
        foreach ($f in $files) { if ($null -eq $newest -or $f.LastWriteTimeUtc -gt $newest.LastWriteTimeUtc) { $newest = $f } }
    }
    if ($null -ne $newest -and $newest.LastWriteTimeUtc -gt $t0) {
        $errors.Add("exe より新しいソース: $($newest.FullName)（更新 $($newest.LastWriteTimeUtc.ToString('s'))Z・exe $($t0.ToString('s'))Z）")
    }
    # ⑷ commit（git があるときだけ）
    $head = ""
    if (-not $NoVersion -and $commit -and $commit -ne "unknown" -and -not $dirty -and (Get-Command git -ErrorAction SilentlyContinue)) {
        $head = (& git -C $Root rev-parse --short HEAD 2>$null | Out-String).Trim()
        if ($LASTEXITCODE -eq 0 -and $head -and -not $head.StartsWith($commit) -and -not $commit.StartsWith($head)) {
            $diff = @(& git -C $Root diff --name-only $commit HEAD -- @($script:NemCorePaths) 2>$null)
            if ($LASTEXITCODE -eq 0 -and $diff.Count -gt 0) { $errors.Add("exe の commit $commit から HEAD $head の間にコアのソースが変わっている（$($diff[0]) ほか $($diff.Count) 件）") }
        }
    }
    $info = "exe=$Exe 版=$have commit=$(if ($commit) { $commit } else { '?' })$(if ($dirty) { '-dirty' }) ビルド=$built 更新=$($t0.ToLocalTime().ToString('yyyy-MM-dd HH:mm:ss'))"
    return [pscustomobject]@{ Ok = ($errors.Count -eq 0); Errors = @($errors); Info = $info }
}
