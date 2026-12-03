# regress から呼ばれない試験・検査の入口（孤児）の検出（共通の部品。dot-source して使う）。tests\regress-orphans\run.ps1 が使い、regress.ps1 の段になる（#119）。
#   . (Join-Path $PSScriptRoot "lib\regress-orphans.ps1")
#   $problems = Get-RegressOrphanProblems -Root <リポジトリの根>      # 文字列の配列（空なら孤児なし）
# 規則:
#   ⑴ 入口 = tests\・scripts\ にある追跡中の .ps1・.py（scripts\lib・scripts\iface・scripts\hooks・scripts\spec-tests の部品は入口でない）。regress.ps1 が呼ぶ（直接・間接）か、
#      regress.ps1 の先頭の「# EXCLUDE: <道> | <理由>」の表（道は / 区切り・* の glob 可）に載るか、のどちらかが要る。どちらでもなければ孤児＝失敗
#   ⑵ 呼ぶ = コメントでない行に、その入口の道（\ か /）、または名前（前後が名前の字でない）がある。名前だけの一致は、同じフォルダか、リポジトリで名前が 1 つだけのとき（.py など .ps1 でない物は常に）だけ数える。
#      出発点は regress.ps1 と、ビルドの入口（CMakeLists.txt・build.ps1・install.ps1。CMake が呼ぶ scripts\make-ico.ps1 など）
#   ⑶ 条件を満たす台本（"steps" を持つ tests\**\*.json）は、そのフォルダが regress の呼ぶ物のどこかに「tests\<フォルダ>」か引用符つきの名前で出るか、表に載ること（30-mac-selftest-remote.json が置き場に入っていなかった）
#   ⑷ CMake の EXCLUDE_FROM_ALL の実行ファイルは、regress の呼ぶ物・部品のどこかにその名前が出るか、表に「cmake:<名前>」で載ること
#   ⑸ 表の行は、理由が空でない・何かに当たる・（ファイルなら）regress から呼ばれていない、こと（古い行・理由なしの行は失敗）
$script:OrphanLibraryDirs = @("scripts/lib/", "scripts/iface/", "scripts/hooks/", "scripts/spec-tests/")

function Get-RegressTrackedFiles([string]$Root) {
    $files = @()
    if (Test-Path -LiteralPath (Join-Path $Root ".git")) {
        $files = @(& git -C $Root ls-files tests scripts 2>$null | ForEach-Object { $_ -replace '\\', '/' })
        if ($LASTEXITCODE -ne 0) { $files = @() }
    }
    if ($files.Count -eq 0) {
        foreach ($d in "tests", "scripts") {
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
    $texts = @{ "scripts/regress.ps1" = (Read-NonCommentText $regress) }
    $reached = New-Object System.Collections.Generic.HashSet[string]
    [void]$reached.Add("scripts/regress.ps1")
    $queue = New-Object System.Collections.Generic.Queue[string]; $queue.Enqueue("scripts/regress.ps1")
    foreach ($seed in "CMakeLists.txt", "build.ps1", "install.ps1") {   # ビルド・配置の入口が呼ぶ物（CMake の make-ico など）も呼ばれている
        $sp = Join-Path $Root $seed
        if (Test-Path -LiteralPath $sp) { $texts[$seed] = Read-NonCommentText $sp; $queue.Enqueue($seed) }
    }
    $libsLoaded = $false
    while ($queue.Count -gt 0) {
        $cur = $queue.Dequeue()
        foreach ($e in $entries) {
            if ($reached.Contains($e)) { continue }
            if (Test-MentionsFile $texts[$cur] $cur $e $nameCount) {
                [void]$reached.Add($e)
                # この検査自身の試験（変異用の入口の名前を文字列で持つ）の中身は、ほかの入口を「呼んでいる」証拠にしない（作り物の名前が本物の孤児を隠した）
                $texts[$e] = if ($e -eq "tests/regress-orphans/run.ps1") { "" } else { Read-NonCommentText (Join-Path $Root $e) }
                $queue.Enqueue($e)
            }
        }
        if (-not $libsLoaded -and ($texts[$cur] -match 'iface[\\/]|lib[\\/]|iface-diff|\$PSScriptRoot')) {
            $libsLoaded = $true
            foreach ($lb in $libs) { $texts[$lb] = Read-NonCommentText (Join-Path $Root $lb) }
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
        $dirUsed = ($pool -match ("tests[\\/]" + [regex]::Escape($dir.Substring(6).Replace('/', '\')) + "(?![\w\-])")) -or ($pool -match ("tests[\\/]" + [regex]::Escape($dir.Substring(6)) + "(?![\w\-])")) -or ($pool -match ('"' + [regex]::Escape($base) + '"'))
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
