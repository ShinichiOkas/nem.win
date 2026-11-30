# 計測の場面の定義（scripts/perf.ps1）。場面を足すときに触るのはこのファイルだけ（書き方は docs/performance.md の「測定器の使い方」）。
#   このファイルは UTF-8 BOM 付き。

# ---- 測定用のファイル（毎回同じ中身を、一時フォルダに作る。UTF-8・LF） ----

# 日本語を含む普通の文章の 1 行
function Get-TextLine([int]$i) {
    return "$i : nem は軽快なエディタです。起動は速く、打鍵はすぐ画面に出ます。The quick brown fox jumps over the lazy dog ($i)."
}

# 色付けの対象になる C 系の行（10 行で 1 つの関数）
function Get-JsLine([int]$i) {
    switch ($i % 10) {
        0 { return "// 関数 $i : 日本語のコメント。値を 2 倍にして返す" }
        1 { return "function value$i(input, options) {" }
        2 { return "  const label = `"項目 $i の値`";" }
        3 { return "  let total = input * 2 + $i;" }
        4 { return "  if (options && options.verbose) {" }
        5 { return "    console.log(label, total);" }
        6 { return "  }" }
        7 { return "  return total;" }
        8 { return "}" }
        default { return "" }
    }
}

# spec: @{ Name='a.txt'; Kind='text'|'js'|'longline'; Lines=N または Chars=N; Needles=K（"needle" を等間隔に K 個）; Tail='末尾の行' }
function New-PerfFile([string]$dir, $spec) {
    $path = Join-Path $dir $spec.Name
    $text = New-Object System.Text.StringBuilder
    if ($spec.Kind -eq "longline") {
        $unit = "長い 1 行の本文 long line の中身 0123456789。"
        while ($text.Length -lt $spec.Chars) { [void]$text.Append($unit) }
        $text.Length = $spec.Chars
        [void]$text.Append("`n")
    } else {
        $every = 0
        if ($spec.Needles) { $every = [Math]::Max(1, [int][Math]::Floor($spec.Lines / $spec.Needles)) }
        $placed = 0
        for ($i = 0; $i -lt $spec.Lines; $i++) {
            if ($spec.Kind -eq "js") { $line = Get-JsLine $i } else { $line = Get-TextLine $i }
            if ($every -gt 0 -and $placed -lt $spec.Needles -and ($i % $every) -eq ($every - 1)) {
                if ($spec.Kind -eq "js") { $line += " // needle" } else { $line += " needle" }
                $placed++
            }
            [void]$text.Append($line).Append("`n")
        }
    }
    if ($spec.Tail) { [void]$text.Append($spec.Tail).Append("`n") }
    Write-Utf8File $path $text.ToString()
    return $path
}

# ---- 場面 ----
# 打鍵の場面（Kind='keys'）の手順:
#   @{ Name='名前'; Keys=@('C-f'); Repeat=50 }            Keys の打鍵を 1 打ずつ測る（'text:abc' は 3 打）
#   Before / After: 繰り返しのたびに前後で送る打鍵（測らない）。Measure=$false: 手順の全部を測らない
#   MaxSeconds: この手順の繰り返しを打ち切る時間（既定 15。1 回は必ず送る）。Timeout: 1 打の上限の秒（既定 60。超えたら場面を中断して記録）
#   @{ Name='x'; Action='memory' } / @{ Action='idle'; Seconds=10 } / @{ Action='jsbench'; Count=200 } / @{ Action='sleep'; Milliseconds=500 }
function Get-PerfScenarios([switch]$Quick) {
    $list = New-Object System.Collections.Generic.List[hashtable]
    $n = 1
    if ($Quick) { $n = 5 }
    function Reps([int]$full) { return [Math]::Max(3, [int]($full / $n)) }

    # 起動の回数（-Quick は 1 回ずつ）
    $firsts = 5; $agains = 10; $opens = 3
    if ($Quick) { $firsts = 1; $agains = 2; $opens = 1 }

    # ---- P1: 起動 ----
    $small = @{ Name = "start.js"; Kind = "js"; Lines = 200 }
    $list.Add(@{ Id = "P1.empty"; Group = "P1"; Kind = "launch"; Title = "空の起動"; Firsts = $firsts; Runs = $agains })
    $list.Add(@{ Id = "P1.file"; Group = "P1"; Kind = "launch"; Title = "ファイルを指定した起動（200 行の .js。色付けあり）"; File = $small; Firsts = $firsts; Runs = $agains })

    # ---- P2: 打鍵から描画まで（小さいファイル） ----
    foreach ($kind in "txt", "js") {
        $fileKind = "text"
        if ($kind -eq "js") { $fileKind = "js" }
        $steps = @(
            @{ Name = "type"; Keys = @('text:abcdefghij'); Repeat = (Reps 6) },
            @{ Name = "DEL"; Keys = @('DEL'); Repeat = (Reps 40) },
            @{ Name = "C-f"; Keys = @('C-f'); Repeat = (Reps 60) },
            @{ Name = "C-n"; Keys = @('C-n'); Repeat = (Reps 60) },
            @{ Name = "C-e"; Before = @('C-a'); Keys = @('C-e'); Repeat = (Reps 40) },
            @{ Name = "RET"; Keys = @('RET'); Repeat = (Reps 20) },
            @{ Name = "M-x"; Keys = @('M-x'); After = @('C-g'); Repeat = (Reps 20) },
            @{ Name = "M-x TAB（forw を補完）"; Before = @('M-x', 'text:forw'); Keys = @('TAB'); After = @('C-g'); Repeat = (Reps 15) },
            @{ Name = "M-x TAB（空。全部の一覧）"; Before = @('M-x'); Keys = @('TAB'); After = @('C-g'); Repeat = (Reps 8) },
            @{ Name = "C-x C-f TAB"; Before = @('C-x', 'C-f'); Keys = @('TAB'); After = @('C-g'); Repeat = (Reps 10) }
        )
        if ($kind -eq "js") {
            $steps += @(
                @{ Name = "TAB（JS の字下げ）"; Before = @('C-n'); Keys = @('TAB'); Repeat = (Reps 20) },
                @{ Name = "閉じ波括弧（electric の字下げ）"; Keys = @('char:}'); After = @('DEL'); Repeat = (Reps 15) }
            )
        }
        $list.Add(@{ Id = "P2.$kind"; Group = "P2"; Kind = "keys"; Title = "200 行の .$kind での打鍵"; File = @{ Name = "keys.$kind"; Kind = $fileKind; Lines = 200 }; Steps = $steps })
    }

    # ---- P3: 大きいファイルを開いて最初に描くまで ----
    $sizes = @(@{ tag = "1k"; lines = 1000 }, @{ tag = "10k"; lines = 10000 }, @{ tag = "100k"; lines = 100000 })
    foreach ($kind in "txt", "js") {
        $fileKind = "text"
        if ($kind -eq "js") { $fileKind = "js" }
        foreach ($s in $sizes) {
            $list.Add(@{ Id = "P3.$kind.$($s.tag)"; Group = "P3"; Kind = "launch"; Title = "$($s.lines) 行の .$kind を指定して起動"
                         File = @{ Name = "open$($s.tag).$kind"; Kind = $fileKind; Lines = $s.lines }; Warmup = $true; Runs = $opens })
        }
    }
    foreach ($c in @(@{ tag = "10k"; chars = 10000 }, @{ tag = "100k"; chars = 100000 }, @{ tag = "1m"; chars = 1000000 })) {
        $list.Add(@{ Id = "P3.longline.$($c.tag)"; Group = "P3"; Kind = "launch"; Title = "長い 1 行（$($c.chars) 字の .txt）を指定して起動"
                     File = @{ Name = "long$($c.tag).txt"; Kind = "longline"; Chars = $c.chars }; Warmup = $true; Runs = $opens })
    }

    # ---- P4: 大きいファイルでの操作（行が手順、列が大きさの表になる） ----
    foreach ($kind in "txt", "js") {
        $fileKind = "text"
        if ($kind -eq "js") { $fileKind = "js" }
        foreach ($s in $sizes) {
            $middle = [string][int]($s.lines / 2)
            # 10 万行は 1 打が重いので、手順ごとの繰り返しを短く打ち切る（1 回の計測を 3 分以内に収める）
            $limit = 6
            if ($s.lines -ge 100000) { $limit = 3 }
            $steps = @(
                @{ Name = "挿入@先頭"; Keys = @('text:a'); Repeat = (Reps 8); MaxSeconds = $limit },
                @{ Name = "削除@先頭"; Keys = @('DEL'); Repeat = (Reps 8); MaxSeconds = $limit },
                @{ Name = "C-f@先頭"; Keys = @('C-f'); Repeat = (Reps 10); MaxSeconds = $limit },
                @{ Name = "C-n@先頭"; Keys = @('C-n'); Repeat = (Reps 30); MaxSeconds = $limit },
                @{ Name = "C-v"; Keys = @('C-v'); Repeat = (Reps 10); MaxSeconds = $limit },
                @{ Name = "M->（初回）"; Keys = @('M->') },
                @{ Name = "M-<"; Keys = @('M-<'); After = @('M->'); Repeat = 3; MaxSeconds = $limit },
                @{ Name = "挿入@末尾"; Keys = @('text:a'); Repeat = (Reps 8); MaxSeconds = $limit },
                @{ Name = "削除@末尾"; Keys = @('DEL'); Repeat = (Reps 8); MaxSeconds = $limit },
                @{ Name = "中ほどへ"; Measure = $false; Keys = @('M-g', 'g', "text:$middle", 'RET') },
                @{ Name = "挿入@中ほど"; Keys = @('text:a'); Repeat = (Reps 8); MaxSeconds = $limit },
                @{ Name = "削除@中ほど"; Keys = @('DEL'); Repeat = (Reps 8); MaxSeconds = $limit },
                @{ Name = "C-n@中ほど"; Keys = @('C-n'); Repeat = (Reps 20); MaxSeconds = $limit },
                @{ Name = "C-x u（挿入の取り消し）"; Before = @('text:a'); Keys = @('C-x', 'u'); Repeat = 3; MaxSeconds = $limit },
                @{ Name = "先頭へ"; Measure = $false; Keys = @('M-<') },
                @{ Name = "C-s（開始）"; Keys = @('C-s') },
                @{ Name = "C-s の 1 字（末尾の ZZEND を探す）"; Keys = @('text:ZZEND'); MaxSeconds = 20 },
                @{ Name = "検索を終える"; Measure = $false; Keys = @('RET') }
            )
            $list.Add(@{ Id = "P4.$kind.$($s.tag)"; Group = "P4"; Kind = "keys"; Title = ".$kind の操作 $($s.lines) 行"
                         File = @{ Name = "op$($s.tag).$kind"; Kind = $fileKind; Lines = $s.lines; Tail = "ZZEND" }; Steps = $steps })
        }
    }

    # M-%（全置換）と、その取り消し。行数と一致の数を別々に変える
    foreach ($c in @(@{ tag = "1k-100"; lines = 1000; needles = 100 }, @{ tag = "10k-10"; lines = 10000; needles = 10 },
                     @{ tag = "10k-100"; lines = 10000; needles = 100 }, @{ tag = "10k-1000"; lines = 10000; needles = 1000 },
                     @{ tag = "100k-10"; lines = 100000; needles = 10 }, @{ tag = "100k-100"; lines = 100000; needles = 100 })) {
        $steps = @(
            @{ Name = "M-% の入力"; Measure = $false; Keys = @('M-%', 'text:needle', 'RET', 'text:thread', 'RET') },
            @{ Name = "全置換（!）"; Keys = @('char:!'); Timeout = 90 },
            @{ Name = "C-x u（全置換の取り消し）"; Before = @('C-x'); Keys = @('u'); Timeout = 90 }
        )
        $list.Add(@{ Id = "P4.replace.$($c.tag)"; Group = "P4"; Kind = "keys"; Title = "全置換: $($c.lines) 行の .txt で一致 $($c.needles) 件"
                     File = @{ Name = "rep$($c.tag).txt"; Kind = "text"; Lines = $c.lines; Needles = $c.needles }; Steps = $steps })
    }

    # 長い 1 行での操作
    foreach ($c in @(@{ tag = "10k"; chars = 10000 }, @{ tag = "100k"; chars = 100000 }, @{ tag = "1m"; chars = 1000000 })) {
        $steps = @(
            @{ Name = "挿入@行頭"; Keys = @('text:a'); Repeat = (Reps 6); MaxSeconds = 8 },
            @{ Name = "削除@行頭"; Keys = @('DEL'); Repeat = (Reps 6); MaxSeconds = 8 },
            @{ Name = "C-f@行頭"; Keys = @('C-f'); Repeat = (Reps 10); MaxSeconds = 6 },
            @{ Name = "C-e"; Before = @('C-a'); Keys = @('C-e'); Repeat = 3; MaxSeconds = 8 },
            @{ Name = "挿入@行末"; Keys = @('text:a'); Repeat = (Reps 6); MaxSeconds = 8 },
            @{ Name = "削除@行末"; Keys = @('DEL'); Repeat = (Reps 6); MaxSeconds = 8 },
            @{ Name = "C-b@行末"; Keys = @('C-b'); Repeat = (Reps 10); MaxSeconds = 6 }
        )
        $list.Add(@{ Id = "P4.longline.$($c.tag)"; Group = "P4"; Kind = "keys"; Title = "長い 1 行の操作 $($c.chars) 字"
                     File = @{ Name = "oplong$($c.tag).txt"; Kind = "longline"; Chars = $c.chars }; Steps = $steps })
    }

    # ---- P5: 軽さ ----
    $idle = 20
    if ($Quick) { $idle = 3 }
    $list.Add(@{ Id = "P5.empty"; Group = "P5"; Kind = "keys"; Title = "空の起動の後のメモリ・待機中の CPU・JS の往復"
                 Steps = @(@{ Name = "memory"; Action = "memory" }, @{ Name = "idle"; Action = "idle"; Seconds = $idle },
                           @{ Name = "jsbench"; Action = "jsbench"; Count = 200 }) })
    $touch = @(
        @{ Name = "touch"; Measure = $false; Keys = @('M->', 'M-<') },
        @{ Name = "memory"; Action = "memory" }, @{ Name = "idle"; Action = "idle"; Seconds = $idle }
    )
    $list.Add(@{ Id = "P5.js1k"; Group = "P5"; Kind = "keys"; Title = "1000 行の .js を開いた後（末尾まで送って戻る）のメモリ・待機中の CPU"
                 File = @{ Name = "mem1k.js"; Kind = "js"; Lines = 1000 }; Steps = $touch })
    $list.Add(@{ Id = "P5.txt100k"; Group = "P5"; Kind = "keys"; Title = "10 万行の .txt を開いた後（末尾まで送って戻る）のメモリ・待機中の CPU"
                 File = @{ Name = "mem100k.txt"; Kind = "text"; Lines = 100000 }; Steps = $touch })
    $list.Add(@{ Id = "P5.js100k"; Group = "P5"; Kind = "keys"; Title = "10 万行の .js を開いた後（末尾まで送って戻る）のメモリ・待機中の CPU"
                 File = @{ Name = "mem100k.js"; Kind = "js"; Lines = 100000 }; Steps = $touch })
    $list.Add(@{ Id = "P5.size"; Group = "P5"; Kind = "sizes"; Title = "exe と配置物の大きさ" })

    # ---- P6: 測定器自体の確かめ ----
    $checkSteps = @(
        @{ Name = "C-f"; Keys = @('C-f'); Repeat = (Reps 60) },
        @{ Name = "type"; Keys = @('text:a'); Repeat = (Reps 60) },
        @{ Name = "C-n"; Keys = @('C-n'); Repeat = (Reps 60) }
    )
    $checkFile = @{ Name = "check.txt"; Kind = "text"; Lines = 200 }
    $list.Add(@{ Id = "P6.repeatA"; Group = "P6"; Kind = "keys"; Title = "同じ場面の 1 回目（200 行の .txt）"; File = $checkFile; Steps = $checkSteps })
    $list.Add(@{ Id = "P6.repeatB"; Group = "P6"; Kind = "keys"; Title = "同じ場面の 2 回目（ばらつきを見る）"; File = $checkFile; Steps = $checkSteps })
    $list.Add(@{ Id = "P6.delay50"; Group = "P6"; Kind = "keys"; Title = "描き始めの前に既知の待ち 50 ms を入れる（NEM_PERF_TEST_DELAY_MS=50）"; File = $checkFile
                 Env = @{ NEM_PERF_TEST_DELAY_MS = "50" }; Steps = $checkSteps })
    $list.Add(@{ Id = "P6.noflush"; Group = "P6"; Kind = "keys"; Title = "計測のときだけ足している Flush を外す（NEM_PERF_NO_FLUSH=1。描き終わりの時間が変わらないかを見る）"; File = $checkFile
                 Env = @{ NEM_PERF_NO_FLUSH = "1" }; Steps = $checkSteps })
    $list.Add(@{ Id = "P6.overhead"; Group = "P6"; Kind = "overhead"; Title = "計測の有効（on）と無効（off）を外の時計で比べる（2000 行の .js、C-f 1000 打の束）"
                 File = @{ Name = "overhead.js"; Kind = "js"; Lines = 2000 }; Runs = (Reps 7); Burst = 1000 })

    return $list.ToArray()
}
