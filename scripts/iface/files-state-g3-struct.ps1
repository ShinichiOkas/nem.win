# グループ 3: 構造のレコード（読み込みの項の対象ファイル・ファイルの種類・履歴の名前・定数・起動の口・インストーラの引数・フックの登録）
#   G1・G2 の観測（$script:G1）と、実機のソース（Get-SourceBlob）・実機の呼び出しで取る。
function Test-FsG3Struct([hashtable]$Ctx) {
    $blob = Get-SourceBlob $Ctx
    $g = $script:G1
    # --- §1.3 の項ごとの読むファイル（実際に読まれたことを G1 で観測したものだけ）
    $s2 = @(); if ($g.macros) { $s2 += "macros.json" }; if ($g.history) { $s2 += "history.json" }; if ($g.compile) { $s2 += "compile-commands.json" }
    Put "load-step:1" @{ files = "" }
    Put "load-step:2" @{ files = (($s2 | Sort-Object) -join ",") }
    Put "load-step:3" @{ files = $(if ($g.custom) { "custom.json" } else { "" }) }
    Put "load-step:4" @{ files = $(if ($g.facesAtStep4) { "custom.json" } else { "" }) }   # 4 の中で faces.js の直後に custom.json の @faces を当てる（g1 の §1.3#4 で確かめた）
    Put "load-step:5" @{ files = "" }
    Put "load-step:6" @{ files = $(if ($g.init) { "init.js" } else { "" }) }
    Put "load-step:7" @{ files = $(if ($script:G4 -and $script:G4.sockOpened) { "nem.sock" } else { "" }) }
    Put "load-step:8" @{ files = "" }
    Put "file:init.js" @{ kind = $(if ($g.init) { "js" } else { "読まれない" }) }
    Put "file:scripts/*.js" @{ kind = $(if ($g.userScript) { "js" } else { "読まれない" }) }
    # --- 履歴の名前（§1.7）: ソースに履歴の種類としてその綴りがあるか
    $md = Read-Utf8 (Join-Path $Ctx.Root "docs\spec\files-state.md")
    foreach ($m in [regex]::Matches((($md -split "\r?\n" | Where-Object { $_ -match '^- 履歴の名前:' }) -join ""), '`([a-z-]+)`')) {
        $n = $m.Groups[1].Value
        Put "history-name:$n" @{ known = $(if ($blob.Contains('L"' + $n + '"') -or $blob.Contains('"' + $n + '"')) { "true" } else { "false（ソースに履歴の名前 $n が無い）" }) }
    }
    # --- 定数（§1.7 の件数の上限・§1.5 の count）: ソースの定数
    $hm = [regex]::Match((Read-Utf8 (Join-Path $Ctx.Root "src\features\persist\History.cpp")), "kLimit\s*=\s*(\d+)")
    Put "const:history-max" @{ value = $(if ($hm.Success) { $hm.Groups[1].Value } else { "（定数が見つからない）" }) }
    $mc = [regex]::Match($blob, 'forever \? (\d+) : count')
    Put "const:macro-count" @{ default = $(if ($g.macroCountDefault) { [string]$g.macroCountDefault } else { "?" }); max = $(if ($mc.Success) { $mc.Groups[1].Value } else { "（定数が見つからない）" }) }
    # --- フックの登録（§3.5）: nem.addHook が受けるか
    $d = New-FsHome $Ctx "hooks" { param($h) }
    $expr = "(function () { var r = {}; ['find-file-hook', 'after-save-hook', 'no-such-hook'].forEach(function (n) { try { nem.addHook(n, 'probe', function () {}); r[n] = 'ok'; } catch (e) { r[n] = 'ERR ' + e; } }); return JSON.stringify(r); })()"
    $r = Invoke-FsRun $Ctx $d $expr
    $o = ConvertFrom-Json $r.result
    foreach ($n in @("find-file-hook", "after-save-hook")) { Put "hook:$n" @{ registered = $(if ($o.$n -eq "ok") { "true" } else { "false（$($o.$n)）" }) } }
    $script:G3Hooks = $o
    # --- 起動の口（§4.2・§4.3・§4.1 の形）: 引数の解釈と URL・開く要求の形をソースの定義から
    $oh = Read-Utf8 (Join-Path $Ctx.Root "src\features\os\OpenRequest.h")
    $om = [regex]::Match($oh, '(?s)struct OpenRequest\s*\{(.*?)\};')
    $keys = @(); foreach ($l in ($om.Groups[1].Value -split "\r?\n")) { if ($l -match '^\s*std::(?:wstring|optional<[^>]+>)\s+(\w+)') { if ($Matches[1] -ne "refused") { $keys += $Matches[1] } } }
    Put "shape:OpenRequest" @{ keys = (($keys | Sort-Object) -join ",") }
    $opr = (Read-Utf8 (Join-Path $Ctx.Root "src\features\os\OpenRequest.cpp")) + "`n" + (Read-Utf8 (Join-Path $Ctx.Root "src\features\os\CommandLine.cpp"))   # 引数の解釈（+N）は CommandLine.cpp
    $plus = $opr -match "L'\+'" -or $opr -match '"\+"' -or $opr -match "L`"\+`""
    $plusCol = $plus -and ($opr -match "L':'")   # +行:桁（cli.md §3）の桁の区切りを読む
    $specForm = ""
    foreach ($l in ($md -split "\r?\n")) { if ($l -match '^\s*nem \[\+行(\[:桁\])?\] ファイル') { $specForm = ($l.Trim() -replace "\s+", " ") } }
    Put "cli:nem-usage" @{ form = $(if ($plusCol -and $specForm) { $specForm } else { "（+行[:桁] の引数を読まない）" }) }
    $urlForm = ""
    foreach ($l in ($md -split "\r?\n")) { if ($l -match '^nemac://open\?path=') { $urlForm = $l.Trim() } }
    $hasUrl = ($opr -match "nemac" -and $opr -match "column")
    Put "url:form" @{ form = $(if ($hasUrl -and $urlForm) { $urlForm } else { "（nemac://open?… を読まない）" }) }
    # --- インストーラの引数（§5.1）
    $ip = Read-Utf8 (Join-Path $Ctx.Root "install.ps1")
    $pm = [regex]::Match($ip, '(?s)param\((.*?)\)\s*\$ErrorActionPreference')
    $ps = @([regex]::Matches($pm.Groups[1].Value, '\[string\]\$(\w+)') | ForEach-Object { $_.Groups[1].Value } | Where-Object { $_ -in @("InstallDir", "AppDir") })
    Put "install:params" @{ params = (($ps | Sort-Object) -join ",") }
}
