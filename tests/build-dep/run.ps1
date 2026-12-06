# built-in の JS の出どころが nem.mac の pin に結ばれていること（差分ビルドが古い JS を新しい exe に載せない）の試験。
# 事故: git pull で nem.win の pin が進んでも、external\nem.mac の作業ツリーは動かない。作業ツリーから写していた build.ps1 は、新しい exe に
# 古い bindings.js を載せ（builtin-bytes も作業ツリーの HEAD と比べて素通り）、起動の誤り「built-in の宣言（bindings.js）を読めない」になった。
# 隔離した一時フォルダに、nem.mac の代わりの小さな git 管理の物（版 A → 版 B）と、B を pin にして作業ツリーを A のままにした親リポジトリを作って確かめる。
# 実物の external\nem.mac・docs\spec・build\ には触れない。窓も exe も起こさない（数秒）。
#   powershell -File tests\build-dep\run.ps1
# 実機の差分ビルド（build\ を残したまま pin を動かして build.ps1 を回す）は -Worktree <作業ツリー> で、その作業ツリーの build\ と external\nem.mac を使う（1〜2 分）。
param([string]$Worktree = "")
$ErrorActionPreference = "Continue"
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-builddep-" + $PID)
$script:fail = 0
$script:n = 0
$env:GIT_CONFIG_GLOBAL = Join-Path $tmp "gitconfig-empty"   # 利用者の git の設定（autocrlf など）を読まない
. (Join-Path $repo "scripts\copy-builtin-scripts.ps1")
. (Join-Path $repo "scripts\lib\remove-nem-tree.ps1")

function Ok([bool]$cond, [string]$name) {
    $script:n++
    if ($cond) { Write-Host "PASS $name" } else { $script:fail++; Write-Host "FAIL $name" }
}
function G([string]$dir, [string[]]$a) {
    $o = & git -C $dir -c user.name=t -c user.email=t@t.invalid -c core.autocrlf=false @a 2>&1 | Out-String
    $script:gitCode = $LASTEXITCODE
    return $o.Trim()
}
function Blob([string]$path) { Get-NemBlobId ([System.IO.File]::ReadAllBytes($path)) }
function Threw([scriptblock]$b) { try { & $b | Out-Null; return $false } catch { return $true } }

try {
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $null = New-Item -ItemType File -Force -Path $env:GIT_CONFIG_GLOBAL
    $mac = Join-Path $tmp "mac"
    $super = Join-Path $tmp "super"
    $sub = Join-Path $super "external\nem.mac"
    # ---- nem.mac の代わり: 版 A（bindings.js・faces.js・crlf.js）→ 版 B（bindings.js を変え、faces.js を消し、new.js を足す）
    $null = G $tmp @("init", "-q", $mac)
    $modes = Join-Path $mac "Resources\scripts"
    New-Item -ItemType Directory -Force -Path $modes | Out-Null
    [System.IO.File]::WriteAllBytes((Join-Path $modes "bindings.js"), [System.Text.Encoding]::UTF8.GetBytes("// version A`n"))
    [System.IO.File]::WriteAllBytes((Join-Path $modes "faces.js"), [System.Text.Encoding]::UTF8.GetBytes("// faces`n"))
    [System.IO.File]::WriteAllBytes((Join-Path $modes "crlf.js"), [System.Text.Encoding]::UTF8.GetBytes("// crlf`r`nline2`r`n"))
    $null = G $mac @("add", "-A"); $null = G $mac @("commit", "-q", "-m", "A")
    $a = G $mac @("rev-parse", "HEAD")
    [System.IO.File]::WriteAllBytes((Join-Path $modes "bindings.js"), [System.Text.Encoding]::UTF8.GetBytes("// version B (declarations moved)`n"))
    Remove-Item -LiteralPath (Join-Path $modes "faces.js")
    [System.IO.File]::WriteAllBytes((Join-Path $modes "new.js"), [System.Text.Encoding]::UTF8.GetBytes("// new in B`n"))
    $null = G $mac @("add", "-A"); $null = G $mac @("commit", "-q", "-m", "B")
    $b = G $mac @("rev-parse", "HEAD")
    $blobB = G $mac @("rev-parse", "$b`:Resources/scripts/bindings.js")
    # ---- 親: pin は B、作業ツリーは A のまま（git pull の後に submodule を動かさなかった形）
    $null = G $tmp @("init", "-q", $super)
    New-Item -ItemType Directory -Force -Path (Join-Path $super "external") | Out-Null
    $null = G $tmp @("clone", "-q", $mac, $sub)
    $null = G $sub @("checkout", "-q", "--detach", $a)
    $null = G $super @("update-index", "--add", "--cacheinfo", "160000,$b,external/nem.mac")
    Ok ((G $sub @("rev-parse", "HEAD")) -eq $a) "setup: 作業ツリーは版 A（古い）"

    Ok ((Get-NemSubmodulePin $sub) -eq $b) "pin は index の B（作業ツリーの A ではない）"
    $dest = Join-Path $tmp "scripts-out"
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    [System.IO.File]::WriteAllText((Join-Path $dest "gone.js"), "// removed upstream`n")
    [System.IO.File]::WriteAllText((Join-Path $dest "faces.js"), "// faces`n")
    $removed = @(Remove-NemStaleBuiltinScripts $sub $dest)
    Ok ($removed -contains "gone.js" -and $removed -contains "faces.js" -and $removed.Count -eq 2) "上流（pin）で無くなった古い .js を消す（gone.js・faces.js）"
    Ok (-not (Test-Path -LiteralPath (Join-Path $dest "gone.js"))) "消した物は残らない"
    $r = @(Copy-NemBuiltinScripts $sub $dest)
    Ok ($r.Count -eq 0) "写した物に『blob と違う』は無い"
    Ok ((Blob (Join-Path $dest "bindings.js")) -eq $blobB) "bindings.js は pin（B）の blob と 1 バイトも違わない（作業ツリーの A ではない）"
    Ok ((Blob (Join-Path $dest "bindings.js")) -ne (Blob (Join-Path $sub "Resources\scripts\bindings.js"))) "（確認）作業ツリーの bindings.js は pin の物と違う＝この試験は古い作業ツリーを再現している"
    Ok (Test-Path -LiteralPath (Join-Path $dest "new.js")) "pin にだけ在る new.js も写す"
    Ok (-not (Test-Path -LiteralPath (Join-Path $dest "faces.js"))) "pin に無い faces.js は写さない"
    $crlf = Get-NemBuiltinBlobs $sub
    Ok ($crlf.ContainsKey("bindings.js") -and $crlf["bindings.js"] -eq $blobB -and -not $crlf.ContainsKey("faces.js")) "Get-NemBuiltinBlobs は pin の表（作業ツリーの表ではない）"
    Ok (([System.IO.File]::ReadAllBytes((Join-Path $dest "bindings.js")).Length) -eq ("// version B (declarations moved)`n").Length) "bindings.js の長さが B"
    $note = Get-NemSubmoduleDriftNote $sub
    Ok ($note -like "*作業ツリー*pin*") "作業ツリーが pin とずれていれば 1 行で知らせる"
    $null = G $sub @("checkout", "-q", "--detach", $b)
    Ok ((Get-NemSubmoduleDriftNote $sub) -eq "") "ずれていなければ何も言わない"
    # crlf.js は A で追加・B でも同じ。バイトのまま（改行の設定に左右されない）
    $null = G $sub @("checkout", "-q", "--detach", $a)
    [void](Copy-NemBuiltinScripts $sub $dest)
    $cr = [System.IO.File]::ReadAllBytes((Join-Path $dest "crlf.js"))
    Ok (($cr | Where-Object { $_ -eq 13 }).Count -eq 2) "CRLF を含む JS も blob のバイトのまま（CR が残る）"

    # ---- 取れない時は黙って別の物を使わず失敗にする
    $null = G $super @("update-index", "--cacheinfo", "160000,0123456789abcdef0123456789abcdef01234567,external/nem.mac")
    Ok (Threw { Get-NemSubmodulePin $sub }) "pin のコミットが手元に無ければ失敗（古い作業ツリーで代用しない）"
    Ok (Threw { Copy-NemBuiltinScripts $sub (Join-Path $tmp "x") }) "そのとき写しもしない"
    $null = G $super @("update-index", "--cacheinfo", "160000,$b,external/nem.mac")
    $empty = Join-Path $tmp "empty"
    New-Item -ItemType Directory -Force -Path (Join-Path $empty "external\nem.mac") | Out-Null
    $null = G $tmp @("init", "-q", $empty)
    $null = G $empty @("update-index", "--add", "--cacheinfo", "160000,$b,external/nem.mac")
    Ok (Threw { Get-NemSubmodulePin (Join-Path $empty "external\nem.mac") }) "サブモジュールが空（未取得）なら失敗"

    # ---- 実機の差分ビルド（任意）: build\ を残したまま pin を動かさず、作業ツリーの submodule を古い版へ動かして build.ps1 → 置いた JS は pin の物
    if ($Worktree) {
        $wt = (Resolve-Path -LiteralPath $Worktree).Path
        $wsub = Join-Path $wt "external\nem.mac"
        $wpin = Get-NemSubmodulePin $wsub
        $oldHead = G $wsub @("rev-parse", "HEAD")
        $pinBlob = (Get-NemBuiltinBlobs $wsub)["bindings.js"]
        $older = @((G $wsub @("log", "--format=%H", "-n", "30", $wpin, "--", "Resources/scripts/bindings.js")) -split "`n" | Where-Object { $_ })
        $other = $null
        foreach ($c in $older) { if ((G $wsub @("rev-parse", "$c`:Resources/scripts/bindings.js")) -ne $pinBlob) { $other = $c; break } }
        if (-not $other) { Write-Host "SKIP 実機の差分ビルド: pin と bindings.js の違う古い版が見つからない" }
        else {
            try {
                $null = G $wsub @("checkout", "-q", "--detach", $other)
                $log = & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $wt "build.ps1") -NoInstall 2>&1 | Out-String
                Ok ($LASTEXITCODE -eq 0) "実機: 作業ツリーの submodule が古くても build.ps1 が通る"
                Ok ($log -like "*作業ツリー*pin*と違う*") "実機: ずれを知らせる"
                Ok ((Blob (Join-Path $wt "build\nem-resources\scripts\bindings.js")) -eq $pinBlob) "実機: build\nem-resources\scripts\bindings.js は pin の blob（作業ツリーの古い版ではない）"
                # JS の包み（js\worker.js）を変えると exe に埋める js_embed.h が作り直される
                $emb = Join-Path $wt "build\generated\js_embed.h"
                $w = Join-Path $wt "js\worker.js"
                $orig = [System.IO.File]::ReadAllBytes($w)
                $h0 = (Blob $emb)
                try {
                    [System.IO.File]::WriteAllBytes($w, $orig + [byte[]](10, 10))
                    $null = & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $wt "build.ps1") -NoInstall 2>&1 | Out-String
                    Ok ((Blob $emb) -ne $h0) "実機: js\worker.js を変えた差分ビルドで js_embed.h が作り直される"
                } finally { [System.IO.File]::WriteAllBytes($w, $orig) }
            } finally { $null = G $wsub @("checkout", "-q", "--detach", $oldHead) }
        }
    }
} finally {
    $null = Remove-NemTree $tmp -Retry 5 -DelayMs 300
}
Write-Host ("build-dep: {0} 件中 {1} 件失敗" -f $script:n, $script:fail)
if ($script:fail) { exit 1 }
exit 0
