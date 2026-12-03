# 試験・確認の入口の絞り込み（-Only・-Family など）の共通の部品（dot-source して使う）。
# 偽の合格を作らない: ⑴ 指定の読み方がゆるい（"a,b"・"a","b" をシェルが引用符つきの 1 語で渡す・`-Only a b` の 2 語目・空白区切り）
# ⑵ 実行した場面が 0 件なら必ず失敗 ⑶ どの場面にも当たらない指定（綴りの誤り）が 1 つでもあれば失敗。
#   . (Join-Path $PSScriptRoot "lib\only-filter.ps1")                  # 呼ぶ側の位置に合わせた相対パス
#   Initialize-NemOnly "verify" $Only $args                            # 指定を集める（$args は -Only の後ろに余った語）
#   if (Test-NemWanted $sceneName) { ...場面を走らせる... }           # 当たった指定と、走らせた件数を数える
#   if (-not (Complete-NemOnly)) { exit 1 }                           # 終わりに: 0 件・当たらない指定があれば「FAIL …」を出して偽を返す
# 指定が空なら全部の場面が対象（0 件の確認は常に効く）。
$script:NemOnlyTool = ""
$script:NemOnlyPatterns = @()
$script:NemOnlyHit = @{}
$script:NemOnlyRan = 0
$script:NemOnlyBad = @()

# 指定の語を 1 つずつに分ける（引用符・空白・カンマ・セミコロンを許す）。"-" で始まる語は引数の誤りとして集める
function ConvertTo-NemNames([object[]]$Values) {
    $out = @()
    foreach ($v in @($Values)) {
        if ($null -eq $v) { continue }
        foreach ($p in ([string]$v -split '[,;\s]+')) {
            $t = $p.Trim().Trim([char]34, [char]39)
            if ($t) { $out += $t }
        }
    }
    return $out   # 呼ぶ側は @(ConvertTo-NemNames ...) で受ける（空・1 件でも配列）
}

function Initialize-NemOnly([string]$Tool, [object[]]$Values = @(), [object[]]$Extra = @()) {
    $script:NemOnlyTool = $Tool
    $script:NemOnlyHit = @{}
    $script:NemOnlyRan = 0
    $script:NemOnlyBad = @()
    $names = @(ConvertTo-NemNames $Values)
    foreach ($x in @(ConvertTo-NemNames $Extra)) {
        if ($x.StartsWith("-")) { $script:NemOnlyBad += $x } else { $names += $x }
    }
    # 既定の "*" だけの指定は「全部」（指定なしと同じ）
    if ($names.Count -eq 1 -and $names[0] -eq "*") { $names = @() }
    $script:NemOnlyPatterns = @($names | Select-Object -Unique)
    foreach ($p in $script:NemOnlyPatterns) { $script:NemOnlyHit[$p] = 0 }
}

# 知らない引数（-Only の綴りの誤りなど。"-" で始まる余りの語）があれば FAIL を書いて偽を返す。Complete-NemOnly を呼ばない入口（絞り込みを別の入口へ渡すだけの物）用
function Test-NemOnlyArgs {
    if ($script:NemOnlyBad.Count -gt 0) {
        Write-Host "FAIL $($script:NemOnlyTool): 知らない引数: $($script:NemOnlyBad -join ' ')（-Only の指定は -Only a,b のように 1 つの引数に）"
        return $false
    }
    return $true
}

# この名前の場面を走らせるか。走らせるなら真を返し、走らせた件数と当たった指定を数える
function Test-NemWanted([string]$Name) {
    $want = $false
    if ($script:NemOnlyPatterns.Count -eq 0) { $want = $true }
    else {
        foreach ($p in $script:NemOnlyPatterns) {
            if ($Name -like $p) { $script:NemOnlyHit[$p] = [int]$script:NemOnlyHit[$p] + 1; $want = $true }
        }
    }
    if ($want) { $script:NemOnlyRan++ }
    return $want
}

# 終わりの確認。0 件・当たらない指定・知らない引数があれば FAIL を書いて偽を返す
function Complete-NemOnly([string]$What = "場面") {
    $ok = $true
    $tool = $script:NemOnlyTool
    if ($script:NemOnlyBad.Count -gt 0) {
        Write-Host "FAIL ${tool}: 知らない引数: $($script:NemOnlyBad -join ' ')（-Only の指定は -Only a,b のように 1 つの引数に）"
        $ok = $false
    }
    $unmatched = @($script:NemOnlyPatterns | Where-Object { [int]$script:NemOnlyHit[$_] -eq 0 })
    if ($unmatched.Count -gt 0) {
        Write-Host "FAIL ${tool}: 該当する${What}が無い指定: $($unmatched -join ', ')"
        $ok = $false
    }
    if ($script:NemOnlyRan -eq 0) {
        Write-Host "FAIL ${tool}: 該当する${What}が無い（実行した${What} 0 件。指定: $(if ($script:NemOnlyPatterns.Count) { $script:NemOnlyPatterns -join ', ' } else { '（全部）' })）"
        $ok = $false
    }
    return $ok
}
