# regress から呼ばれない試験・検査の入口（孤児）の検出（共通の部品。dot-source して使う）。tests\regress-orphans\run.ps1 が使い、regress.ps1 の段になる（#119）。
#   . (Join-Path $PSScriptRoot "lib\regress-orphans.ps1")
#   $problems = Get-RegressOrphanProblems -Root <リポジトリの根>      # 文字列の配列（空なら孤児なし）
# 規則:
#   ⑴ 入口 = tests\・scripts\・docs\ にある追跡中の .ps1・.py（scripts\lib・scripts\iface・scripts\hooks・scripts\spec-tests の部品は入口でない）。regress.ps1 が呼ぶ（直接・間接）か、
#      regress.ps1 の先頭の「# EXCLUDE: <道> | <理由>」の表（道は / 区切り・* の glob 可）に載るか、のどちらかが要る。どちらでもなければ孤児＝失敗
#   ⑵ 呼ぶ = 構文木で取った「呼びの形」の本文（.ps1: 呼び出し演算子 & ・ . のコマンド、先頭が .ps1/.py のコマンド、python・pwsh・powershell・cmd・Start-Process などの下の文字列。
#      変数へ入れた空白のない語・foreach の一覧の語も。失敗メッセージ・Write-Host の文字列・コメントは呼びでない〔#123〕。.py・CMake はコメントでない行）に、その入口の道（\ か /）、または名前（前後が名前の字でない）がある。名前だけの一致は、同じフォルダか、リポジトリで名前が 1 つだけのとき（.py など .ps1 でない物は常に）だけ数える。
#      出発点は regress.ps1 と、ビルドの入口（CMakeLists.txt・build.ps1・install.ps1。CMake が呼ぶ scripts\make-ico.ps1 など）
#   ⑶ 条件を満たす台本（"steps" を持つ tests\**\*.json）は、そのフォルダが regress の呼ぶ物のどこかに「tests\<フォルダ>」か引用符つきの名前で出るか、表に載ること（30-mac-selftest-remote.json が置き場に入っていなかった）
#   ⑷ CMake の EXCLUDE_FROM_ALL の実行ファイルは、regress の呼ぶ物・部品のどこかにその名前が出るか、表に「cmake:<名前>」で載ること
#   ⑸ 表の行は、理由が空でない・何かに当たる・（ファイルなら）regress から呼ばれていない、こと（古い行・理由なしの行は失敗）
$script:OrphanLibraryDirs = @("scripts/lib/", "scripts/iface/", "scripts/hooks/", "scripts/spec-tests/")

function Get-RegressTrackedFiles([string]$Root) {
    $files = @()
    if (Test-Path -LiteralPath (Join-Path $Root ".git")) {
        $files = @(& git -C $Root ls-files tests scripts docs 2>$null | ForEach-Object { $_ -replace '\\', '/' })
        if ($LASTEXITCODE -ne 0) { $files = @() }
    }
    if ($files.Count -eq 0) {
        foreach ($d in "tests", "scripts", "docs") {
            $p = Join-Path $Root $d
            if (Test-Path -LiteralPath $p) { $files += @(Get-ChildItem -LiteralPath $p -Recurse -File | ForEach-Object { $_.FullName.Substring($Root.TrimEnd('\').Length + 1) -replace '\\', '/' }) }
        }
    }
    $files
}
function Read-NonCommentText([string]$Path) {
    $t = [System.IO.File]::ReadAllText($Path)
    ($t -split "\r?\n" | Where-Object { $_ -notmatch '^\s*(#|//)' }) -join "`n"
}
# 呼びの本文（#123）: .ps1 は構文木で、「呼びの形」のコマンドの中の文字列だけを取る。失敗メッセージ・変数への代入・Write-Host の文字列・コメントは入れない。
# 呼びの形 = 呼び出し演算子（& ・ .）のコマンド、先頭が .ps1/.py の道のコマンド（build.ps1 -Target x）、python・pwsh・powershell・cmd・Start-Process など実行ファイルを起こすコマンド。
# そのコマンドの下（引数・(Join-Path $root "道")・-ScriptDir tests\x など）の文字列定数・裸の語を、呼びの本文として連ねる。
# Invoke-Stage "名前" "FAIL …道…" { … } の第 2 引数（メッセージ）は呼びの形の外。
$script:OrphanRunners = @("python", "python3", "py", "pwsh", "powershell", "powershell.exe", "pwsh.exe", "cmd", "cmd.exe", "start-process", "start", "node", "cscript", "wscript")
function Get-CallText([string]$Path, [ref]$ParseError) {
    $tok = $null; $err = $null
    # ParseFile は BOM の無い UTF-8 を、Windows PowerShell 5.1 では ANSI（cp932）で読み、全角括弧の後ろの引用符を飲んで「構文の誤り」にする（#138）。読みを UTF-8 に固定して ParseInput へ渡す
    $ast = [System.Management.Automation.Language.Parser]::ParseInput([System.IO.File]::ReadAllText($Path), $Path, [ref]$tok, [ref]$err)
    if ($err -and $err.Count -gt 0) { $ParseError.Value = $err[0].Message }
    $isCall = {
        param($n)
        if ($n -isnot [System.Management.Automation.Language.CommandAst]) { return $false }
        if ($n.InvocationOperator -eq [System.Management.Automation.Language.TokenKind]::Ampersand -or $n.InvocationOperator -eq [System.Management.Automation.Language.TokenKind]::Dot) { return $true }
        if ($n.CommandElements.Count -eq 0) { return $false }
        $first = $n.CommandElements[0]
        if ($first -isnot [System.Management.Automation.Language.StringConstantExpressionAst]) { return $false }
        $v = [string]$first.Value
        ($v -match '\.(ps1|py)$') -or ($script:OrphanRunners -contains $v.ToLowerInvariant())
    }
    $isStr = { param($x) $x -is [System.Management.Automation.Language.StringConstantExpressionAst] -or $x -is [System.Management.Automation.Language.ExpandableStringExpressionAst] }
    $out = New-Object System.Collections.Generic.List[string]
    foreach ($c in $ast.FindAll($isCall, $true)) {
        foreach ($sc in $c.FindAll($isStr, $true)) { $out.Add([string]$sc.Value) }
    }
    # 変数へ入れた道・名前（$targets = @("nem-term-test") や $dir = Join-Path $repo "tests\doctor"。あとで呼びに使う）も数える。ただし空白を含む文（メッセージ）は数えない
    foreach ($a in $ast.FindAll({ param($n) $n -is [System.Management.Automation.Language.AssignmentStatementAst] }, $true)) {
        foreach ($sc in $a.Right.FindAll($isStr, $true)) { $v = [string]$sc.Value; if ($v -notmatch '\s') { $out.Add($v) } }
    }
    # foreach ($d in "a", "b") { … tests\$d … } の一覧（空白のない語だけ）も同じ
    foreach ($fe in $ast.FindAll({ param($n) $n -is [System.Management.Automation.Language.ForEachStatementAst] }, $true)) {
        foreach ($sc in $fe.Condition.FindAll($isStr, $true)) { $v = [string]$sc.Value; if ($v -notmatch '\s') { $out.Add($v) } }
    }
    $out -join "`n"
}
function Read-CallText([string]$Path, $Problems, [string]$Rel) {
    if ($Path -match '\.ps1$') {
        $pe = $null
        $t = Get-CallText $Path ([ref]$pe)
        if ($pe) { $Problems.Add("構文の誤りで呼びを読めない: $Rel（$pe）") }
        return $t
    }
    Read-NonCommentText $Path
}
function Test-MentionsFile([string]$Text, [string]$FromRel, [string]$ToRel, [hashtable]$NameCount) {
    $name = $ToRel.Substring($ToRel.LastIndexOf('/') + 1)
    $rel1 = [regex]::Escape($ToRel); $rel2 = [regex]::Escape($ToRel.Replace('/', '\'))
    if ($Text -match "(?<![\w\-\.])($rel1|$rel2)(?![\w\-])") { return $true }
    $sameDir = $FromRel.Substring(0, [Math]::Max(0, $FromRel.LastIndexOf('/'))) -eq $ToRel.Substring(0, [Math]::Max(0, $ToRel.LastIndexOf('/')))
    if ($sameDir -or $NameCount[$name] -eq 1 -or $name -notmatch '\.ps1$') { return ($Text -match ("(?<![\w\-\.])" + [regex]::Escape($name) + "(?![\w\-])")) }
    $false
}

function Get-RegressOrphanProblems {
    param([Parameter(Mandatory = $true)][string]$Root)
    $problems = New-Object System.Collections.Generic.List[string]
    $regress = Join-Path $Root "scripts/regress.ps1"
    if (-not (Test-Path -LiteralPath $regress)) { return @("scripts/regress.ps1 が無い") }
    $all = @(Get-RegressTrackedFiles $Root)
    $isLib = { param($f) [bool]($script:OrphanLibraryDirs | Where-Object { $f.StartsWith($_) }) }
    $entries = @($all | Where-Object { $_ -match '\.(ps1|py)$' -and $_ -ne "scripts/regress.ps1" -and -not (& $isLib $_) })
    $libs = @($all | Where-Object { $_ -match '\.(ps1|py|js)$' -and (& $isLib $_) })
    $nameCount = @{}
    foreach ($e in ($entries + $libs)) { $n = $e.Substring($e.LastIndexOf('/') + 1); $nameCount[$n] = 1 + [int]$nameCount[$n] }
    # ---- 表（# EXCLUDE: <道> | <理由>）
    $excludes = New-Object System.Collections.Generic.List[object]
    foreach ($l in ([System.IO.File]::ReadAllText($regress) -split "\r?\n")) {
        if ($l -match '^\s*#\s*EXCLUDE:\s*(\S+)\s*\|\s*(.*)$') { $excludes.Add([pscustomobject]@{ Path = $Matches[1].Replace('\', '/'); Reason = $Matches[2].Trim() }) }
        elseif ($l -match '^\s*#\s*EXCLUDE:') { $problems.Add("表の行の書式が違う（# EXCLUDE: <道> | <理由>）: $($l.Trim())") }
    }
    # ---- 到達（regress.ps1 から。部品 lib・iface は、入口から参照されたら全部読んだことにして、そこに書かれた名前も拾う）
    $texts = @{ "scripts/regress.ps1" = (Read-CallText $regress $problems "scripts/regress.ps1") }
    $reached = New-Object System.Collections.Generic.HashSet[string]
    [void]$reached.Add("scripts/regress.ps1")
    $queue = New-Object System.Collections.Generic.Queue[string]; $queue.Enqueue("scripts/regress.ps1")
    foreach ($seed in "CMakeLists.txt", "build.ps1", "install.ps1") {   # ビルド・配置の入口が呼ぶ物（CMake の make-ico など）も呼ばれている
        $sp = Join-Path $Root $seed
        if (Test-Path -LiteralPath $sp) { $texts[$seed] = Read-CallText $sp $problems $seed; $queue.Enqueue($seed) }
    }
    $libsLoaded = $false
    while ($queue.Count -gt 0) {
        $cur = $queue.Dequeue()
        foreach ($e in $entries) {
            if ($reached.Contains($e)) { continue }
            if (Test-MentionsFile $texts[$cur] $cur $e $nameCount) {
                [void]$reached.Add($e)
                # この検査自身の試験（変異用の入口の名前を文字列で持つ）の中身は、ほかの入口を「呼んでいる」証拠にしない（作り物の名前が本物の孤児を隠した）
                $texts[$e] = if ($e -eq "tests/regress-orphans/run.ps1") { "" } else { Read-CallText (Join-Path $Root $e) $problems $e }
                $queue.Enqueue($e)
            }
        }
        if (-not $libsLoaded -and ($texts[$cur] -match 'iface[\\/]|lib[\\/]|iface-diff|\$PSScriptRoot')) {
            $libsLoaded = $true
            foreach ($lb in $libs) { $texts[$lb] = Read-CallText (Join-Path $Root $lb) $problems $lb }
        }
    }
    $pool = (($texts.Keys | Where-Object { $_ -ne "CMakeLists.txt" } | ForEach-Object { $texts[$_] }) -join "`n")   # CMakeLists.txt 自身の文は含めない（⑷は「CMake の外から呼ばれる」ことを見る）
    # ---- ⑴ 孤児
    foreach ($e in $entries) {
        if ($reached.Contains($e)) { continue }
        $hit = @($excludes | Where-Object { $e -like $_.Path })
        if ($hit.Count -eq 0) { $problems.Add("孤児（regress から呼ばれず、表にも無い）: $e → regress.ps1 の段にするか、先頭の EXCLUDE の表に理由つきで載せる") }
    }
    # ---- ⑶ 条件を満たす台本（steps を持つ json）の置き場
    $jsons = @($all | Where-Object { $_ -match '^tests/.+\.json$' })
    foreach ($j in $jsons) {
        $txt = [System.IO.File]::ReadAllText((Join-Path $Root $j))
        if ($txt -notmatch '"steps"\s*:') { continue }
        $dir = $j.Substring(0, $j.LastIndexOf('/')); $base = $dir.Substring($dir.LastIndexOf('/') + 1)
        $dirUsed = ($pool -match ("tests[\\/]" + [regex]::Escape($dir.Substring(6).Replace('/', '\')) + "(?![\w\-])")) -or ($pool -match ("tests[\\/]" + [regex]::Escape($dir.Substring(6)) + "(?![\w\-])")) -or ($pool -match ('(?m)^' + [regex]::Escape($base) + '\r?$'))
        if (-not $dirUsed -and -not @($excludes | Where-Object { $j -like $_.Path }).Count) { $problems.Add("台本の置き場が regress の呼ぶ物のどこにも出ない: $j → 実行器の -ScriptDir に足すか、表に載せる") }
    }
    # ---- ⑷ CMake の EXCLUDE_FROM_ALL
    $cm = Join-Path $Root "CMakeLists.txt"
    if (Test-Path -LiteralPath $cm) {
        foreach ($m in [regex]::Matches([System.IO.File]::ReadAllText($cm), '(?m)^\s*add_executable\(\s*(\S+)\s+EXCLUDE_FROM_ALL')) {
            $t = $m.Groups[1].Value
            if ($pool -notmatch ("(?<![\w\-])" + [regex]::Escape($t) + "(?![\w\-])") -and -not @($excludes | Where-Object { $_.Path -eq "cmake:$t" }).Count) { $problems.Add("CMake の EXCLUDE_FROM_ALL の $t が regress の呼ぶ物のどこにも出ない → 組んで走らせる段を足すか、表に cmake:$t で載せる") }
        }
    }
    # ---- ⑸ 表の行の健全さ
    foreach ($x in $excludes) {
        if ($x.Reason.Length -lt 10) { $problems.Add("表の行に理由が無い（10 字以上で書く）: $($x.Path)"); continue }
        if ($x.Path.StartsWith("cmake:")) { continue }
        $matched = @($all | Where-Object { $_ -like $x.Path })
        if ($matched.Count -eq 0) { $problems.Add("表の行が何にも当たらない（古い行。消す）: $($x.Path)"); continue }
        foreach ($mf in $matched) { if ($reached.Contains($mf) -and (Test-MentionsFile $texts["scripts/regress.ps1"] "scripts/regress.ps1" $mf $nameCount)) { $problems.Add("表に載っているのに regress.ps1 が直接呼んでいる（古い行。消す）: $mf") } }
    }
    $problems.ToArray()
}
