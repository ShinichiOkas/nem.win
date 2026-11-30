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
