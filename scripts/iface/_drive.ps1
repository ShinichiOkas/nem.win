# 抽出器（features・packages・files-state・conformance-scripts）が使う、実機（nem --drive）で JS の式を評価する道具（dot-source して使う）。
#   隔離環境: NEM_HOME・USERPROFILE・LOCALAPPDATA を $Ctx.OutDir の下へ向け、NEM_NO_SHELL_REGISTER・NEM_NO_CLIPBOARD・NEM_NO_CREDENTIALS・NEM_SHELL_OFFSCREEN を立てる。
#   利用者の nem・%USERPROFILE%\.nem・窓・クリップボードには触れない。
. (Join-Path $PSScriptRoot "_lib.ps1")
. (Join-Path (Split-Path $PSScriptRoot -Parent) "lib\drive-judge.ps1")   # drive の終了コード・step-error を失敗にする（#122）
$script:IfaceDriveDir = $PSScriptRoot   # 読み込んだ時点の置き場（関数の中の $PSScriptRoot は呼んだ側の置き場になることがある）

# 隔離した状態の置き場を作る（毎回空から。$Setup = { param($home) ... } で中身を置く）
function New-IfaceHome([hashtable]$Ctx, [string]$Name, [scriptblock]$Setup = $null) {
    $dir = Join-Path $Ctx.OutDir ("drive-" + $Name)
    $homeDir = Join-Path $dir "home"   # webview2 の子が local\ を握っていることがある。作り直すのは home（状態の置き場）だけ
    if (Test-Path -LiteralPath $homeDir) { $null = Remove-NemTree $homeDir -Throw }
    New-Item -ItemType Directory -Force -Path (Join-Path $dir "home"), (Join-Path $dir "local") | Out-Null
    # 空のプロファイルでの WebView2 の初回の起動は、混んでいると JS の時間切れ（30 秒）・drive の 300 秒を超える（#72・#80）。暖めた雛形を 1 度だけ写す（scripts\webview-profile.ps1）
    if (-not (Test-Path -LiteralPath (Join-Path $dir "local\Microsoft"))) {
        . (Join-Path (Split-Path $PSScriptRoot -Parent) "lock.ps1")
        . (Join-Path (Split-Path $PSScriptRoot -Parent) "webview-profile.ps1")
        if (-not $script:IfaceWvTemplateDone) { $script:IfaceWvTemplate = Get-NemWebViewTemplate -Exe $Ctx.Exe -Repo $Ctx.Root; $script:IfaceWvTemplateDone = $true }
        Copy-NemWebViewProfile -Template $script:IfaceWvTemplate -LocalDir (Join-Path $dir "local")
    }
    if ($Setup) { & $Setup (Join-Path $dir "home") }
    $dir
}

# nem --drive を隔離環境で 1 回走らせ、出力の文字列を返す。$Lines は台本の行。$ExtraArgs は -q など。
function Invoke-IfaceDrive1([hashtable]$Ctx, [string]$Dir, [string[]]$Lines, [string[]]$ExtraArgs = @()) {
    if (-not (Test-Path -LiteralPath $Ctx.Exe)) { throw "実機がない: $($Ctx.Exe)" }
    $scriptFile = Join-Path $Dir "script.txt"
    $outFile = Join-Path $Dir "out.txt"
    if (Test-Path -LiteralPath $outFile) { Remove-Item -LiteralPath $outFile -Force }
    [System.IO.File]::WriteAllText($scriptFile, (($Lines -join "`n") + "`n"), $script:Utf8)
    $envs = @{ NEM_HOME = (Join-Path $Dir "home"); USERPROFILE = $Dir; LOCALAPPDATA = (Join-Path $Dir "local"); NEM_NO_SHELL_REGISTER = "1"
        NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1" }
    $saved = @{}
    . (Join-Path (Split-Path $PSScriptRoot -Parent) "lock.ps1")
    $lock = Enter-NemLock
    try {
        foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
        $a = @("--drive", ('"' + $scriptFile + '"'), ('"' + $outFile + '"')) + $ExtraArgs
        $p = Start-Process -FilePath $Ctx.Exe -ArgumentList $a -WorkingDirectory $Dir -PassThru -WindowStyle Hidden
        $null = $p.Handle
        if (-not $p.WaitForExit(300000)) { $p.Kill(); $p.WaitForExit(5000) | Out-Null; throw "nem --drive が 300 秒で終わらない" }
    } finally {
        Exit-NemLock $lock
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    }
    if (-not (Test-Path -LiteralPath $outFile)) { throw "nem --drive が出力を作らない" }
    $text = [System.IO.File]::ReadAllText($outFile, [System.Text.Encoding]::UTF8)
    $dp = @(Get-DriveRawProblems -Out $text -Code $p.ExitCode -NoKeyError)   # key-error を意図して引く台本があるので、終了コードと step-error だけ
    if ($dp.Count) { throw "nem --drive が失敗: $($dp -join '; ')" }
    $text = $text -replace " +<cursor \d+>", ""
    $text -replace "\\ *(\{[^}]*\})?[ ]*\r?\n\| ", ""   # 折り返しの印（行末の \ と色の範囲の注記）を戻す
}

# 起動の JS（WebView2）が時間切れになることがある（負荷・初回）。最大 3 回やり直す
function Invoke-IfaceDrive([hashtable]$Ctx, [string]$Dir, [string[]]$Lines, [string[]]$ExtraArgs = @()) {
    for ($i = 1; $i -le 3; $i++) {
        $t = Invoke-IfaceDrive1 $Ctx $Dir $Lines $ExtraArgs
        if ($t -notmatch "JavaScript の応答がありません|bindings\.js\) を読めない|bindings\.js）を読めない") { return $t }
    }
    throw "起動の JS が 3 回とも時間切れ"
}

# JS の式（文字列を返す 1 行）を評価し、結果の文字列を返す。台本の行は M-: → *scratch* に結果を書く → write-file で result.txt in Dir へ（画面の行数に左右されない）
function Invoke-IfaceEval([hashtable]$Ctx, [string]$Dir, [string]$Expr, [string[]]$ExtraArgs = @(), [string[]]$Before = @()) {
    $resultFile = Join-Path $Dir "result.txt"
    if (Test-Path -LiteralPath $resultFile) { Remove-Item -LiteralPath $resultFile -Force }
    $slash = $resultFile.Replace([string][char]92, "/")
    $lines = @("dump") + @($Before) + @("key M-:", "type nem.setBufferText('*scratch*', ($Expr)); nem.call('write-file', {path: '$slash'}); 1", "key RET", "dump")
    $null = Invoke-IfaceDrive $Ctx $Dir $lines $ExtraArgs
    if (-not (Test-Path -LiteralPath $resultFile)) { throw "式の結果が書かれない（$Expr）" }
    Read-Utf8 $resultFile
}

# ---- 仕様の文言（誤り・知らせ・エコーなど、一字一句そろえる文）の抽出と、実機のソースでの有無
# 仕様の側: 章の中の `...`（インラインコード）のうち、<…> の穴があり日本語を 4 字以上含むもの、または「: 」「／」「（」を含む日本語の文言。
#   規則: 穴 <…> を持ち日本語 4 字以上 → 文言。穴の無い文言は「誤り」「知らせ」「エコー」の語が同じ行にある物だけ（手で書き写さない・規則だけ）
function Get-SpecMessages([string]$Text) {
    $res = New-Object System.Collections.ArrayList
    $jp = "[぀-ヿ一-鿿]"
    foreach ($line0 in ($Text -split "\r?\n")) {
        # 文言の中にバッククォートを含むものは二重のバッククォートで囲んで書く（`` File `<パス>' exists; overwrite?  ``。前後の空白 1 つは囲みの一部）。先に取り、行から除く
        $line = $line0
        foreach ($dm in [regex]::Matches($line0, '(?<!`)``\s(.+?)\s``(?!`)')) {
            $ds = $dm.Groups[1].Value
            if ([regex]::Matches($ds, $jp).Count -lt 4) { continue }
            if (($ds -match "<[^>]+>") -or $line0 -match '文言は|誤り\s*`|エコー|聞く') { [void]$res.Add($ds.Trim()) }
        }
        $line = [regex]::Replace($line0, '(?<!`)``\s.+?\s``(?!`)', "")
        foreach ($m in [regex]::Matches($line, "``([^``\r\n]+)``")) {
            $s = $m.Groups[1].Value.Trim()
            if ([regex]::Matches($s, $jp).Count -lt 4) { continue }
            $hasHole = $s -match "<[^>]+>"
            if ($hasHole -or $line -match '文言は|誤り\s*`|エコー') {
                if ($s -match "^(//|\{|\[|nem\.|nem -|reason:|M-x|C-|<f1>)" -or $s.Contains("/") -or $s -match '^"') { continue }
                [void]$res.Add($s)
            }
        }
    }
    @($res | Sort-Object -Unique)
}
# 文言から、ソースにあるはずの固定の断片（穴の外の最長の部分）を取る
function Get-MessageNeedle([string]$Msg) {
    $segs = @($Msg -split "<[^>]*>" | ForEach-Object { $_.Trim() } | Where-Object { $_.Length -gt 0 })
    # 「（」「）」「…」の外の最長
    $best = ""
    foreach ($s in $segs) { foreach ($t in ($s -split "[（）…／]")) { $t = $t.Trim(" ", ":", ",", "、", "：", "`"", "'"); if ($t.Length -gt $best.Length) { $best = $t } } }
    $best
}
# 実機のソース（C++・同梱の JS）に断片があるか。結果は 1 回だけ読む（ファイルの全文を 1 つの文字列に）
function Get-SourceBlob([hashtable]$Ctx) {
    if (-not $script:SrcBlob) {
        $sb = New-Object System.Text.StringBuilder
        $dirs = @("src", "include", "js", "resources\scripts")
        $dirs += (Join-Path (Split-Path $Ctx.Exe -Parent) "nem-resources\scripts")   # 配布先の built-in package（同梱の JS）
        foreach ($d in $dirs) {
            $p = if ([System.IO.Path]::IsPathRooted($d)) { $d } else { Join-Path $Ctx.Root $d }
            if (-not (Test-Path -LiteralPath $p)) { continue }
            foreach ($f in (Get-ChildItem -LiteralPath $p -Recurse -File -Include *.cpp, *.h, *.js, *.mm -ErrorAction SilentlyContinue)) {
                [void]$sb.AppendLine((Read-Utf8 $f.FullName))
            }
        }
        foreach ($f in @("install.ps1", "build.ps1", "install.bat")) {   # インストーラ（files-state.md §5.1 の AGENT_INSTALL_DIR など）
            $p = Join-Path $Ctx.Root $f
            if (Test-Path -LiteralPath $p) { [void]$sb.AppendLine((Read-Utf8 $p)) }
        }
        $script:SrcBlob = $sb.ToString()
    }
    $script:SrcBlob
}

# ---- -Static のための実機の写し: 実機を起こした回の win の戻りを out\nem に置き、-Static はそれを読む（実行ファイルの印が合うときだけ）
function Get-ExeStamp([hashtable]$Ctx) {
    if (-not (Test-Path -LiteralPath $Ctx.Exe)) { return "no-exe" }
    $i = Get-Item -LiteralPath $Ctx.Exe
    "{0}:{1}:{2}" -f $i.Length, $i.LastWriteTimeUtc.Ticks, (Get-IfaceExtractorsHash)
}
# 抽出器（scripts\iface\*.ps1 の全部。共通の部品 _lib・_drive・_live も含む）と lock.ps1 の中身の SHA-256。写しの印に入れる（#118: 抽出器を直しても exe が同じなら古い写しを読んだ）
function Get-IfaceExtractorsHash {
    if (-not $script:IfaceExtractorsHash) {
        $sha = [System.Security.Cryptography.SHA256]::Create()
        $buf = New-Object System.IO.MemoryStream
        # 並べ方は序数（Windows PowerShell 5.1 と pwsh 7 で Sort-Object の並びが違い、同じ中身でも印が食い違った）
        $paths = New-Object System.Collections.Generic.List[string]
        foreach ($f in @(Get-ChildItem -LiteralPath $script:IfaceDriveDir -Filter *.ps1 -File)) { $paths.Add($f.FullName) }
        $lock = Join-Path $script:IfaceDriveDir "..\lock.ps1"   # 試験用の小さな根には無いことがある
        if (Test-Path -LiteralPath $lock) { $paths.Add((Resolve-Path -LiteralPath $lock).Path) }
        $names = @{}; foreach ($pp in $paths) { $names[$pp] = [System.IO.Path]::GetFileName($pp) }
        $sorted = @($paths | ForEach-Object { $names[$_] + "|" + $_ })
        [Array]::Sort($sorted, [System.StringComparer]::Ordinal)
        foreach ($e in $sorted) {
            $full = $e.Substring($e.IndexOf("|") + 1)
            $n = [System.Text.Encoding]::UTF8.GetBytes([System.IO.Path]::GetFileName($full)); $buf.Write($n, 0, $n.Length)
            $b = [System.IO.File]::ReadAllBytes($full); $buf.Write($b, 0, $b.Length)
        }
        $script:IfaceExtractorsHash = -join ($sha.ComputeHash($buf.ToArray()) | Select-Object -First 8 | ForEach-Object { $_.ToString("x2") })
    }
    $script:IfaceExtractorsHash
}function Save-WinCache([hashtable]$Ctx, [string]$Name, $Recs) {
    $dir = Join-Path $Ctx.Root "out\iface"
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $o = [pscustomobject]@{ stamp = (Get-ExeStamp $Ctx); recs = @($Recs) }
    [System.IO.File]::WriteAllText((Join-Path $dir ("win-" + $Name + ".json")), ($o | ConvertTo-Json -Depth 6), $script:Utf8)
}
function Read-WinCache([hashtable]$Ctx, [string]$Name) {
    # 実機の写し（実行ファイルの印が合う物）。無い・古いときは $null（呼ぶ側が実機を起こして作り直す）
    $p = Join-Path $Ctx.Root ("out\iface\win-" + $Name + ".json")
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    $o = ConvertFrom-Json (Read-Utf8 $p)
    if ($o.stamp -ne (Get-ExeStamp $Ctx)) { return $null }
    foreach ($r in @($o.recs)) {
        $a = [ordered]@{}
        foreach ($pr in $r.attrs.PSObject.Properties) { $a[$pr.Name] = [string]$pr.Value }
        [pscustomobject]@{ family = $r.family; id = $r.id; attrs = $a; planned = [bool]$r.planned }
    }
}

# 文言の固定の断片（穴 <…> と … で区切った各部分。3 字以上）が全部ソースにあるか。全部あれば "" を、無い断片があればその最初の物を返す
function Find-MissingMessagePart([string]$Msg, [string]$Blob) {
    $parts = @($Msg -split "<[^>]*>|…" | ForEach-Object { $_.Trim(" ", ":", ",", "、", "：", "`"", "'", "（", "）", "・", "／", "/") } | Where-Object { $_.Length -ge 3 })
    if ($parts.Count -eq 0) { return "（固定の断片が無い）" }
    foreach ($p in $parts) { if (-not $Blob.Contains($p)) { return $p } }
    ""
}
