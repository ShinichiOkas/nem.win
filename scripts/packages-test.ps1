# パッケージ（docs/spec/packages.md）の確かめ: 隔離した NEM_HOME の scripts\ に見本のパッケージを置き、nem --drive（窓なし）で
# 読み込みの順・ヘッダの解析・要求の判定・誤りの表示・-q・package-load-list・user-scripts-directory・list-packages・describe-package を調べる。
# 利用者の ~/.nem は読まない・書かない（NEM_HOME・USERPROFILE・LOCALAPPDATA を本体の out\ の下へ向ける）。クリップボード・OS への登録・窓には触れない。
# 先に tests\packages の単体の確かめ（nem-package-test.exe）も走らせる。pwsh 7 で走らせる。
#   pwsh -NoProfile -File scripts\packages-test.ps1 [-Exe build\nem.exe] [-Only <シナリオ名>…]
param(
    [string]$Exe = "",
    [string[]]$Only = @()
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
. (Join-Path $PSScriptRoot "lib\only-filter.ps1")
Initialize-NemOnly "packages-test" $Only $args   # "a,b"・"a","b"・-Only a b を全部読む。0 件・当たらない指定は終わりで失敗
$repo = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$work = Join-Path $repo ("out\pkg-test-" + $PID)
New-Item -ItemType Directory -Force -Path $work | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
. (Join-Path $PSScriptRoot "lock.ps1")
. (Join-Path $PSScriptRoot "lib\drive-judge.ps1")   # drive の終了コード・step-error を失敗にする（#122）
. (Join-Path $PSScriptRoot "webview-profile.ps1")

$script:fail = 0
$script:checks = 0
function Check([string]$name, [bool]$ok, [string]$detail = "") {
    $script:checks++
    if (-not $ok) { $script:fail++; Write-Host "FAIL $name $detail" }
}
function Write-Text([string]$path, [string]$text) {
    New-Item -ItemType Directory -Force -Path (Split-Path $path -Parent) | Out-Null
    [System.IO.File]::WriteAllText($path, $text, $utf8)
}

# ---- 見本のパッケージ
function New-Home([string]$name) {
    $home1 = Join-Path $work $name
    New-Item -ItemType Directory -Force -Path (Join-Path $home1 "home\scripts"), (Join-Path $home1 "local") | Out-Null
    # 空のプロファイルの初回起動は HDD が混むと 30 秒を超える（issue #72）。暖めた雛形を写して始める
    if (-not $script:tplDone) { $script:tpl = Get-NemWebViewTemplate -Exe $Exe -Repo $repo; $script:tplDone = $true }
    Copy-NemWebViewProfile -Template $script:tpl -LocalDir (Join-Path $home1 "local")
    $s = Join-Path $home1 "home\scripts"
    Write-Text (Join-Path $s "a.js") "// a --- 正しいヘッダの見本`n// Version: 1.2`n// Package-Requires: nem 0.1, generate 1`n// Keywords: sample, test`n// URL: https://example.invalid/a`n// Author: tester`nglobalThis.ORDER = (globalThis.ORDER || []).concat(['a']);`n"
    Write-Text (Join-Path $s "b.js") "globalThis.ORDER = (globalThis.ORDER || []).concat(['b']);`n"
    Write-Text (Join-Path $s "c.js") "// c --- 存在しない機能を要求する`n// Package-Requires: nosuch 1, nem 9`nglobalThis.C_RAN = true;`n"
    Write-Text (Join-Path $s "d.js") "// d --- 壊れた Package-Requires`n// Package-Requires: (emacs `"27`")`nglobalThis.D_RAN = true;`n"
    Write-Text (Join-Path $s "e.js") "this is a syntax error (`n"
    Write-Text (Join-Path $s "f.js") "// f --- 壊れた Version（版は不明で読む）`n// Version: 1.x`nglobalThis.ORDER = (globalThis.ORDER || []).concat(['f']);`n"
    Write-Text (Join-Path $s "g.js") "// g --- generate の大版が違う`n// Package-Requires: generate 2`nglobalThis.G_RAN = true;`n"
    Write-Text (Join-Path $s "h.js") "// h --- 小版が足りない`n// Package-Requires: generate 1.9`nglobalThis.H_RAN = true;`n"
    # 読まない物
    Write-Text (Join-Path $s ".#x.js") "globalThis.TEMP_RAN = true;`n"
    Write-Text (Join-Path $s "#y.js") "globalThis.TEMP_RAN = true;`n"
    Write-Text (Join-Path $s "z.js~") "globalThis.TEMP_RAN = true;`n"
    Write-Text (Join-Path $s "w.txt") "globalThis.TEMP_RAN = true;`n"
    Write-Text (Join-Path $s "sub\s.js") "globalThis.TEMP_RAN = true;`n"
    # 同名（built-in と同じ名前）。doctor.js の写しにヘッダを付けない（バイトは同じ）
    Copy-Item -LiteralPath (Join-Path $repo "external\nem.mac\Resources\scripts\doctor.js") -Destination (Join-Path $s "doctor.js")
    Write-Text (Join-Path $home1 "home\init.js") "globalThis.ORDER = (globalThis.ORDER || []).concat(['init']);`n"
    return $home1
}

# 1 回の起動: 台本（行の配列）を nem --drive へ渡し、出力の文字列を返す。-q などは $extra
function Invoke-Drive([string]$dir, [string[]]$lines, [string[]]$extra = @()) {
    $scriptFile = Join-Path $dir "script.txt"
    $outFile = Join-Path $dir "out.txt"
    if (Test-Path -LiteralPath $outFile) { Remove-Item -LiteralPath $outFile -Force }
    Write-Text $scriptFile (($lines -join "`n") + "`n")
    $envs = @{ NEM_HOME = (Join-Path $dir "home"); USERPROFILE = $dir; LOCALAPPDATA = (Join-Path $dir "local"); NEM_NO_SHELL_REGISTER = "1"
        NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1" }
    $saved = @{}
    $lock = Enter-NemLock
    try {
        foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
        $a = @("--drive", ('"' + $scriptFile + '"'), ('"' + $outFile + '"')) + $extra
        $p = Start-Process -FilePath $Exe -ArgumentList $a -WorkingDirectory $dir -PassThru -WindowStyle Hidden
        $null = $p.Handle
        if (-not $p.WaitForExit(90000)) { $p.Kill(); $p.WaitForExit(5000) | Out-Null; Write-Host "FAIL timeout"; $script:fail++; throw "nem --drive が時間切れ（応答しない exe。以降の場面を中止して失敗にする）" }
        $driveCode = if ($p.HasExited) { $p.ExitCode } else { $null }
    } finally {
        Exit-NemLock $lock
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    }
    if (-not (Test-Path -LiteralPath $outFile)) { return "" }
    $text = [System.IO.File]::ReadAllText($outFile, [System.Text.Encoding]::UTF8)
    foreach ($dp in @(Get-DriveRawProblems -Out $text -Code $driveCode)) { Write-Host "FAIL drive: $dp"; $script:fail++ }   # 終了コード・step-error・key-error（#122）
    return ($text -replace "\\ *(\{[^}]*\})?[ ]*\r?\n\| ", "")   # 折り返しの印（行末の \ と、色の範囲の注記）を戻す
}

# eval の結果を *scratch* に書いて見せる台本（M-: で式を評価。式は 1 行）
function Eval-Lines([string]$expr) {
    return @("key M-:", "type nem.setBufferText('*scratch*', $expr); 1", "key RET", "key M-x", "type switch-to-buffer", "key RET", "type *scratch*", "key RET", "dump")
}
$report = "[globalThis.ORDER ? globalThis.ORDER.join(',') : 'none', 'C=' + globalThis.C_RAN, 'D=' + globalThis.D_RAN, 'G=' + globalThis.G_RAN, 'H=' + globalThis.H_RAN, 'TEMP=' + globalThis.TEMP_RAN].join(' ') + '\n' + nem.packages().map(function (p) { return p.origin + ':' + p.name + ' ' + p.status + ' ' + p.version + ' [' + (p.reason || '') + ']'; }).join('\n')"

function Run-Scenario([string]$name, [scriptblock]$body) {
    if (-not (Test-NemWanted $name)) { return }
    Write-Host "[packages] $name"
    & $body
}

try {
    # ---- 単体（ヘッダの解析・要求の判定・package-load-list）
    $unit = Join-Path (Split-Path $Exe -Parent) "nem-package-test.exe"
    if (Test-Path -LiteralPath $unit) {
        $o = & $unit
        Check "unit" ($LASTEXITCODE -eq 0) ($o -join " | ")
        Write-Host "[packages] unit: $(@($o)[-1])"
    } else { Write-Host "[packages] WARN: nem-package-test.exe が無い（build.ps1 -Target nem-package-test）" }

    Run-Scenario "default" {
        $d = New-Home "default"
        $out = Invoke-Drive $d (@("dump") + (Eval-Lines $report))
        # 起動の知らせ: JS の誤り → パッケージを読み込まなかった（files-state §1.3 の 3 と 4 の間）
        $iErr = $out.IndexOf("JS の読み込みで誤り: e.js:")
        $iSkip = $out.IndexOf("パッケージを読み込まなかった: ")
        Check "default.startup-error" ($iErr -ge 0) "知らせに e.js の誤りが無い"
        Check "default.startup-skipped-after-error" ($iSkip -gt $iErr -and $iErr -ge 0) "順が違う"
        foreach ($s in @("c（nosuch 1 が要る・この nem には無い／nem 9 が要る・この nem は 0.1.1）", "d（Package-Requires の形が読めない: (emacs `"27`")）", "g（generate 2 が要る・この nem は 1.0（大版が違う））", "h（generate 1.9 が要る・この nem は 1.0）")) {
            Check "default.startup-skipped $s" $out.Contains($s) "知らせに無い"
        }
        # 読み込みの順: built-in → a → b → f → init（名前の順・init.js が最後）。読まない物は評価されない
        Check "default.order" $out.Contains("a,b,f,init C=undefined D=undefined G=undefined H=undefined TEMP=undefined") "ORDER が違う"
        foreach ($row in @("user:a loaded 1.2 []", "user:b loaded null []", "user:f loaded null []", "user:e error null [SyntaxError", "user:c skipped null [nosuch 1 が要る", "user:d skipped null [Package-Requires の形が読めない", "built-in:packages loaded 1.2 []", "built-in:doctor loaded null []", "user:doctor loaded null []")) {
            Check "default.row $row" $out.Contains($row) "表に無い"
        }
        Check "default.no-temp-files" (-not $out.Contains("user:#y") -and -not $out.Contains("user:s ") -and -not $out.Contains("user:w ") -and -not $out.Contains("user:z") -and -not $out.Contains(":.#x")) "一時ファイル・下位・.txt が表にある"
        # 並び（読んだ順）: built-in が先、user が後
        Check "default.built-in-before-user" ($out.IndexOf("built-in:packages") -lt $out.IndexOf("user:a ")) "built-in が先でない"
    }

    Run-Scenario "quick" {
        $d = New-Home "quick"
        Write-Text (Join-Path $d "home\custom.json") '{"font-size": 21}'
        $expr = "[nem.getOption('font-size'), globalThis.ORDER ? 'ran' : 'none', nem.packages().filter(function (p) { return p.origin === 'user'; }).map(function (p) { return p.name + ':' + p.status + ':' + p.reason; }).join(',')].join(' ')"
        $out = Invoke-Drive $d (@("dump") + (Eval-Lines $expr) + @("key M-x", "type save-options", "key RET", "dump")) @("-q")
        Check "quick.custom-not-read" $out.Contains("13 none") "custom.json の値を読んだ・init を読んだ"
        Check "quick.user-disabled" ($out.Contains("a:disabled:-q で起動しているので読まない") -and $out.Contains("e:disabled:-q で起動しているので読まない")) "user が disabled でない"
        Check "quick.no-skip-notice" (-not $out.Contains("パッケージを読み込まなかった") -and -not $out.Contains("JS の読み込みで誤り")) "意図して読まなかった物が知らせに出ている"
        Check "quick.save-refused" $out.Contains("-q で起動しているので custom.json に保存しません") "save-options が拒まれない"
        Check "quick.custom-intact" ((Get-Content -LiteralPath (Join-Path $d "home\custom.json") -Raw) -eq '{"font-size": 21}') "custom.json が書き換わった"
        # --no-init-file も同じ
        $out2 = Invoke-Drive $d (Eval-Lines $expr) @("--no-init-file")
        Check "quick.long-name" $out2.Contains("13 none") "--no-init-file が効かない"
    }

    Run-Scenario "load-list" {
        $d = New-Home "loadlist"
        Write-Text (Join-Path $d "home\custom.json") '{"package-load-list": ["all", "!b", "!doctor"]}'
        $out = Invoke-Drive $d (Eval-Lines $report)
        Check "loadlist.excluded" ($out.Contains("user:b disabled null [package-load-list で除外されている]") -and $out.Contains("user:doctor disabled null [package-load-list で除外されている]")) "! の除外が効かない"
        Check "loadlist.others-loaded" ($out.Contains("user:a loaded 1.2") -and $out.Contains("a,f,init ")) "ほかが読まれない: $($out -replace '\s+',' ')"
        Check "loadlist.builtin-doctor-unaffected" $out.Contains("built-in:doctor loaded") "built-in に効いている"
        Write-Text (Join-Path $d "home\custom.json") '{"package-load-list": ["a"]}'
        $out = Invoke-Drive $d (Eval-Lines $report)
        Check "loadlist.only-a" ($out.Contains("user:a loaded") -and $out.Contains("user:b disabled null [package-load-list に無い]") -and $out.Contains("a,init ")) "名前の列挙が効かない"
        Check "loadlist.no-notice" (-not $out.Contains("パッケージを読み込まなかった: b")) "意図して読まなかった物が知らせに出ている"
    }

    Run-Scenario "directory" {
        $d = New-Home "dir"
        Write-Text (Join-Path $d "home\alt\q.js") "// q --- 別の置き場`nglobalThis.ORDER = (globalThis.ORDER || []).concat(['q']);`n"
        Write-Text (Join-Path $d "home\custom.json") '{"user-scripts-directory": "alt"}'
        $out = Invoke-Drive $d (Eval-Lines $report)
        Check "dir.relative" ($out.Contains("user:q loaded") -and -not $out.Contains("user:a ") -and $out.Contains("q,init ")) "相対の置き場が ~/.nem からにならない"
        # 無い置き場は誤りでない
        Write-Text (Join-Path $d "home\custom.json") '{"user-scripts-directory": "~/.nem/no-such-dir"}'
        $out = Invoke-Drive $d (Eval-Lines $report)
        Check "dir.missing-ok" ($out.Contains("init ") -and -not $out.Contains("user:") -and -not $out.Contains("JS の読み込みで誤り")) "無い置き場で誤りになる"
    }

    Run-Scenario "api" {
        $d = New-Home "api"
        $expr = "[nem.specVersion, (function () { nem.specVersion = 'x'; return nem.specVersion; })(), Object.keys(nem.features()).slice(0, 6).join(','), Object.keys(nem.features()).slice(6).join(','), nem.features().generate, nem.features() !== nem.features(), typeof nem.packages, nem.packages()[0].file.indexOf(String.fromCharCode(92)) < 0].join('\n')"
        $out = Invoke-Drive $d (Eval-Lines $expr)
        $flat = ($out -replace " *<cursor 0>", "") -replace "[\r\n]+\| ", "/"
        Check "api.values" $flat.Contains("/0.1.1/0.1.1/buffer,command,option,mode,hook,face/project,timer,ai-preset,platform,generate,package/1.0/true/function/true") "nem.specVersion・features: $flat"
    }

    Run-Scenario "describe" {
        $d = New-Home "describe"
        $lines = @("key M-x", "type describe-package", "key RET", "type doctor", "key RET", "dump",
                   "key M-:", "type nem.call('describe-package', {name: 'a'}); 1", "key RET", "dump",
                   "key M-:", "type nem.call('describe-package', {name: 'c'}); 1", "key RET", "dump",
                   "key M-:", "type nem.call('describe-package', {name: 'nosuch'}); 1", "key RET", "dump")
        $out = Invoke-Drive $d $lines
        foreach ($s in @("パッケージ a（user・loaded）", "版: 1.2", "説明: 正しいヘッダの見本", "✓ nem 0.1", "✓ generate 1", "Keywords: sample, test", "URL: https://example.invalid/a", "Author: tester",
                         "パッケージ c（user・skipped）", "✗ nosuch 1", "✗ nem 9", "理由: nosuch 1 が要る")) {
            Check "describe.$s" $out.Contains($s) "*Help* に無い"
        }
        Check "describe.same-name-both" ($out.Contains("パッケージ doctor（built-in・loaded）") -and $out.Contains("パッケージ doctor（user・loaded）")) "同名の 2 つが出ない"
        Check "describe.unknown" $out.Contains("describe-package: 知らないパッケージ: nosuch") "知らない名前の誤りの文言"
    }

    Run-Scenario "list-packages" {
        $d = New-Home "list"
        $lines = @("key M-x", "type list-packages", "key RET", "dump", "key ?", "dump", "key q", "dump")
        $out = Invoke-Drive $d $lines
        Check "list.mode" ($out.Contains("(Packages)") -and $out.Contains("*Packages*")) "モード名・バッファ名"
        Check "list.header" ($out -match "nem 0\.1\.\d+ \([^)]*\)（共通仕様 0\.1\.1）  built-in \d+・user \d+") "先頭の要約の行"
        Check "list.columns" $out.Contains("名前") "列の見出し"
        Check "list.user-dir-line" $out.Contains("user package の置き場: ") "user package の置き場の行（user-scripts-directory の絶対パス）"
        Check "list.describe-key" $out.Contains("パッケージ ") "? で説明が出ない"
        Check "list.q-closes" $out.Contains("##### dump") "q"
    }

    # Emacs の package-menu-mode-map（package.el 3127-3154）・special-mode-map（simple.el 580-590）と同じキー。
    # RET = package-menu-describe-package・g・r = revert-buffer（revert-buffer-function）・i d x U = 予約（未実装と答える）
    Run-Scenario "list-packages-keys" {
        $d = New-Home "listkeys"
        $lines = @("key M-x", "type list-packages", "key RET", "dump",
                   "key RET", "dump",
                   "key q", "dump",
                   "key M-:", "type nem.setBufferText('*Packages*', 'JUNKTEXT1'); 1", "key RET", "dump",
                   "key g", "dump",
                   "key M-:", "type nem.setBufferText('*Packages*', 'JUNKTEXT2'); 1", "key RET", "dump",
                   "key r", "dump",
                   "key i", "dump", "key d", "dump", "key x", "dump", "key U", "dump")
        $out = Invoke-Drive $d $lines
        $parts = $out -split "##### dump"
        Check "keys.sections" ($parts.Count -ge 12) "dump の数: $($parts.Count)"
        if ($parts.Count -ge 12) {
            Check "keys.list-opened" ($parts[1].Contains("*Packages*") -and $parts[1].Contains("名前")) "list-packages"
            Check "keys.ret-describes" $parts[2].Contains("パッケージ ") "RET が package-menu-describe-package でない"
            Check "keys.q-back" ($parts[3].Contains("*Packages*") -and $parts[3].Contains("名前")) "q で *Packages* へ戻らない"
            Check "keys.junk1" ($parts[4].Contains("JUNKTEXT1")) "前提の書き換えが効かない"
            Check "keys.g-reverts" ($parts[5].Contains("名前") -and -not $parts[5].Contains("JUNKTEXT1") -and -not $parts[5].Contains("読み直せません")) "g が revert-buffer（モードの revert）で読み直さない"
            Check "keys.junk2" ($parts[6].Contains("JUNKTEXT2")) "前提の書き換えが効かない（2）"
            Check "keys.r-reverts" ($parts[7].Contains("名前") -and -not $parts[7].Contains("JUNKTEXT2") -and -not $parts[7].Contains("読み直せません")) "r が revert-buffer でない"
            foreach ($pair in @(@(8, "i", "package-menu-mark-install"), @(9, "d", "package-menu-mark-delete"), @(10, "x", "package-menu-execute"), @(11, "U", "package-menu-mark-upgrades"))) {
                Check "keys.reserved-$($pair[1])" $parts[$pair[0]].Contains("未実装: $($pair[2])") "$($pair[1]) が「未実装: $($pair[2])」と答えない"
            }
        }
    }

    # 予約の 4 コマンドは登録簿で implemented: false（CLAUDE.md の決まり: 中身が無いコマンドは defineUnimplemented）。package-menu-refresh は持たない
    Run-Scenario "registry" {
        $d = New-Home "registry"
        $reg = Join-Path $d "registry.json"
        $envs = @{ NEM_HOME = (Join-Path $d "home"); USERPROFILE = $d; LOCALAPPDATA = (Join-Path $d "local"); NEM_NO_SHELL_REGISTER = "1"
            NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1" }
        $saved = @{}
        $lock = Enter-NemLock
        try {
            foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
            $p = Start-Process -FilePath $Exe -ArgumentList @("--dump-registry", ('"' + $reg + '"')) -WorkingDirectory $d -PassThru -WindowStyle Hidden
            $null = $p.Handle
            if (-not $p.WaitForExit(90000)) { $p.Kill(); $p.WaitForExit(5000) | Out-Null; Write-Host "FAIL timeout"; $script:fail++; throw "nem --dump-registry が時間切れ（応答しない exe。以降の場面を中止して失敗にする）" }
        } finally {
            Exit-NemLock $lock
            foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
        }
        Check "registry.written" (Test-Path -LiteralPath $reg) "registry.json が出ない"
        if (Test-Path -LiteralPath $reg) {
            $j = Get-Content -Raw -Encoding UTF8 -LiteralPath $reg | ConvertFrom-Json
            $cmds = @{}
            foreach ($c in $j.commands) { $cmds[$c.name] = $c }
            foreach ($n in @("package-menu-mark-install", "package-menu-mark-delete", "package-menu-execute", "package-menu-mark-upgrades")) {
                Check "registry.$n" ($cmds.ContainsKey($n) -and $cmds[$n].implemented -eq $false) "$n が implemented: false でない"
            }
            Check "registry.no-package-menu-refresh" (-not $cmds.ContainsKey("package-menu-refresh")) "package-menu-refresh が残っている（Emacs では revert-buffer の旧名）"
            Check "registry.list-packages-implemented" ($cmds.ContainsKey("list-packages") -and $cmds["list-packages"].implemented -eq $true) "list-packages"
        }
    }
} finally {
    $null = Remove-NemTree $work
}
Write-Host "[packages] $script:checks checks, $script:fail failed"
if (-not (Complete-NemOnly "シナリオ")) { exit 1 }   # 実行したシナリオが 0 件・当たらない指定は偽の合格にしない
exit $(if ($script:fail -gt 0) { 1 } else { 0 })
