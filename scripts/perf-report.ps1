# scripts/perf.ps1 の表の部分（画面の要約・docs/perf/summary.json・docs/performance.md の表）。単独では走らせない。
#   このファイルは UTF-8 BOM 付き。

function Get-MetricValue($metrics, [string]$key, [string]$field = "median") {
    if ($metrics.Contains($key)) { return $metrics[$key][$field] }
    return $null
}

# 手順の名前の一覧（指標の鍵の "手順/…" の先頭。出た順）
function Get-StepNames($metrics) {
    $names = [ordered]@{}
    foreach ($key in $metrics.Keys) { $names[($key -split '/')[0]] = $true }
    return ,@($names.Keys)
}

# 手順の主な区間（中央値の大きい順に count 個）
function Get-TopSpans($metrics, [string]$step, [int]$count = 4, [double]$minimum = 0.05) {
    $prefix = "$step/span:"
    $found = @()
    foreach ($key in $metrics.Keys) {
        if ($key.StartsWith($prefix)) {
            $v = [double]$metrics[$key].median
            if ($v -ge $minimum) { $found += [pscustomobject]@{ name = $key.Substring($prefix.Length); value = $v } }
        }
    }
    return ,@($found | Sort-Object -Property value -Descending | Select-Object -First $count)
}

function Format-TopSpans($spans) {
    return (@($spans | ForEach-Object { "$($_.name) $(Format-Number $_.value)" }) -join "、")
}

function Format-KeysTable($scenario) {
    $m = $scenario.metrics
    $lines = New-Object System.Collections.Generic.List[string]
    $rows = New-Object System.Collections.Generic.List[string]
    $others = New-Object System.Collections.Generic.List[string]
    foreach ($step in (Get-StepNames $m)) {
        if ($m.Contains("$step/handle")) {
            $n = $m["$step/handle"].n
            $rows.Add("| $step | $n | $(Format-Number (Get-MetricValue $m "$step/handle")) | $(Format-Number (Get-MetricValue $m "$step/toDraw")) | $(Format-Number (Get-MetricValue $m "$step/toDraw" "p95")) | $(Format-Number (Get-MetricValue $m "$step/toDraw" "max")) | $(Format-Number (Get-MetricValue $m "$step/total")) | $(Format-Number (Get-MetricValue $m "$step/total" "p95")) | $(Format-Number (Get-MetricValue $m "$step/total" "max")) | $(Format-TopSpans (Get-TopSpans $m $step)) |")
        } else {
            foreach ($key in $m.Keys) {
                if (-not $key.StartsWith("$step/")) { continue }
                $v = $m[$key]
                $others.Add("| $key | $($v.n) | $(Format-Number $v.median) | $(Format-Number $v.p95) | $(Format-Number $v.max) | $($v.unit) |")
            }
        }
        if ($m.Contains("$step/paintsPerKey")) { $others.Add("| $step/paintsPerKey（2 回以上描いた打鍵の描画の回数） | $($m["$step/paintsPerKey"].n) | $(Format-Number $m["$step/paintsPerKey"].median) | $(Format-Number $m["$step/paintsPerKey"].p95) | $(Format-Number $m["$step/paintsPerKey"].max) | count |") }
        if ($m.Contains("$step/timeoutAfter")) { $others.Add("| $step/timeoutAfter | 1 | $(Format-Number (Get-MetricValue $m "$step/timeoutAfter")) | - | - | ms（打ち切り） |") }
    }
    if ($rows.Count -gt 0) {
        $lines.Add("| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |")
        $lines.Add("|---|---:|---:|---:|---:|---:|---:|---:|---:|---|")
        $lines.AddRange($rows)
    }
    if ($others.Count -gt 0) {
        if ($rows.Count -gt 0) { $lines.Add("") }
        $lines.Add("| 指標 | n | 中央値 | p95 | 最大 | 単位 |")
        $lines.Add("|---|---:|---:|---:|---:|---|")
        $lines.AddRange($others)
    }
    return ($lines -join "`n")
}

# 起動の場面: 指標ごとに first（新しい写しと空の利用者データ）と again を並べる。印は again の時刻の順。
function Format-LaunchTable($scenario) {
    $m = $scenario.metrics
    $names = [ordered]@{}
    foreach ($key in $m.Keys) {
        $parts = $key -split '/', 2
        if ($parts[0] -eq "first" -or $parts[0] -eq "again") { $names[$parts[1]] = $true }
    }
    $ordered = @($names.Keys | Where-Object { $_ -like "mark:*" } | Sort-Object { $v = Get-MetricValue $m "again/$_"; if ($null -eq $v) { [double](Get-MetricValue $m "first/$_") } else { [double]$v } })
    $outside = @($names.Keys | Where-Object { $_ -notlike "mark:*" -and $_ -notlike "span:*" })
    $spans = @($names.Keys | Where-Object { $_ -like "span:*" } | Sort-Object { - [double](Get-MetricValue $m "again/$_") } |
        Where-Object { [double](Get-MetricValue $m "again/$_") -ge 0.5 -or [double](Get-MetricValue $m "first/$_") -ge 0.5 })
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |")
    $lines.Add("|---|---:|---:|---:|---:|---:|---:|")
    foreach ($name in @($outside) + @($ordered) + @($spans)) {
        $f = "-"; $fn = "-"
        if ($m.Contains("first/$name")) { $f = Format-Number $m["first/$name"].median; $fn = $m["first/$name"].n }
        $a = "-"; $p = "-"; $x = "-"; $an = "-"
        if ($m.Contains("again/$name")) { $e = $m["again/$name"]; $a = Format-Number $e.median; $p = Format-Number $e.p95; $x = Format-Number $e.max; $an = $e.n }
        $lines.Add("| $name | $f | $fn | $a | $p | $x | $an |")
    }
    $memory = @($m.Keys | Where-Object { $_ -like "memory/*" })
    if ($memory.Count -gt 0) {
        $lines.Add("")
        $lines.Add("| メモリ（起動の 2 秒後） | 値 | 単位 |")
        $lines.Add("|---|---:|---|")
        foreach ($key in $memory) { $lines.Add("| $key | $(Format-Number $m[$key].median) | $($m[$key].unit) |") }
    }
    return ($lines -join "`n")
}

function Format-PlainTable($scenario) {
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("| 指標 | n | 中央値 | p95 | 最大 | 最小 | 単位 |")
    $lines.Add("|---|---:|---:|---:|---:|---:|---|")
    foreach ($key in $scenario.metrics.Keys) {
        $v = $scenario.metrics[$key]
        $lines.Add("| $key | $($v.n) | $(Format-Number $v.median) | $(Format-Number $v.p95) | $(Format-Number $v.max) | $(Format-Number $v.min) | $($v.unit) |")
    }
    return ($lines -join "`n")
}

# 大きさを変えた場面（id が 組.種類.大きさ）を、行が手順・列が大きさの表にする。値は打鍵→描画の中央値（描けなければ処理の中央値）と主な区間。
function Format-SizePivot($entries) {
    $columns = @($entries.Keys)
    $steps = [ordered]@{}
    foreach ($id in $columns) {
        foreach ($step in (Get-StepNames $entries[$id].metrics)) {
            if ($entries[$id].metrics.Contains("$step/handle") -or $entries[$id].metrics.Contains("$step/timeoutAfter")) { $steps[$step] = $true }
        }
    }
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("| 操作（打鍵→描き始め ／ →描き終わりの中央値 ms。括弧は描き始めまでで自分の時間が最も大きい区間） | " + ($columns -join " | ") + " |")
    $lines.Add("|---|" + ("---:|" * $columns.Count))
    foreach ($step in $steps.Keys) {
        $cells = foreach ($id in $columns) {
            $m = $entries[$id].metrics
            if ($m.Contains("$step/timeoutAfter")) { "打ち切り（$(Format-Number (Get-MetricValue $m "$step/timeoutAfter")) 超）" }
            elseif ($m.Contains("$step/handle")) {
                $v = Get-MetricValue $m "$step/toDraw"
                if ($null -eq $v) { $v = Get-MetricValue $m "$step/handle" }
                # 描き始めより後の区間（draw.*）は、描き始めまでの値の内訳ではないので除く
                $top = @(Get-TopSpans $m $step 20 0.5 | ForEach-Object { $_ } | Where-Object { -not $_.name.StartsWith("draw.") })
                $total = Get-MetricValue $m "$step/total"
                $text = Format-Number $v
                if ($null -ne $total) { $text += " ／ $(Format-Number $total)" }
                if ($top.Count -gt 0) { $text += "（$($top[0].name) $(Format-Number $top[0].value)）" }
                $text
            } else { "-" }
        }
        $lines.Add("| $step | " + ($cells -join " | ") + " |")
    }
    return ($lines -join "`n")
}

function Format-ScenarioStamp($scenario) {
    $r = $scenario.run
    $b = $scenario.batch
    $i = $scenario.info
    $text = "測定: $($r.date)、commit $($r.commit)"
    if ($r.sourceDirty) { $text += "（作業中の変更あり）" }
    $text += "、$($r.buildType)、CPU 前 $($b.cpuBefore)% / 中 $($b.cpuDuring)% / 後 $($b.cpuAfter)%"
    if ($b.rejected) { $text += "【採らない: 負荷が高い $($b.compilers)】" }
    if ($i.window) { $text += "、窓 $($i.window)" }
    if ($i.occludedSamples) { $text += "、**画面が隠れた描画 $($i.occludedSamples) 件**（見えた描画 $($i.visibleSamples) 件。隠れた分は描き終わりの時間と draw.* に入れない）" } else { $text += "、隠れた描画なし（$($i.visibleSamples) 件）" }
    if ($i.aborted) { $text += "、**中断: $($i.aborted)**" }
    if ($i.skippedSteps -and @($i.skippedSteps).Count -gt 0) { $text += "、時間切れで飛ばした手順: $(@($i.skippedSteps) -join ',')" }
    if ($i.contaminated) { $text += "、**打鍵の数が合わない（外からの入力の混入の疑い）**" }
    if ($i.nestedPaintSamples) { $text += "、1 打で 2 回以上描いた打鍵 $($i.nestedPaintSamples) 件" }
    if ($i.nestedKeys) { $text += "、打鍵の処理の途中に配られた打鍵のメッセージ $($i.nestedKeys) 件" }
    return $text
}

function Format-GroupBody($group, $entries) {
    $lines = New-Object System.Collections.Generic.List[string]
    $pivots = [ordered]@{}
    $singles = [ordered]@{}
    foreach ($id in $entries.Keys) {
        $parts = $id -split '\.'
        if ($group -eq "P4" -and $parts.Count -ge 3) {
            $prefix = ($parts[0..($parts.Count - 2)] -join '.')
            if (-not $pivots.Contains($prefix)) { $pivots[$prefix] = [ordered]@{} }
            $pivots[$prefix][$id] = $entries[$id]
        } else { $singles[$id] = $entries[$id] }
    }
    foreach ($prefix in $pivots.Keys) {
        $lines.Add("#### $prefix（$($pivots[$prefix][@($pivots[$prefix].Keys)[0]].title -replace ' \d.*$', '')）")
        $lines.Add("")
        $lines.Add((Format-SizePivot $pivots[$prefix]))
        $lines.Add("")
        foreach ($id in $pivots[$prefix].Keys) { $lines.Add("- $id $(Format-ScenarioStamp $pivots[$prefix][$id])") }
        $lines.Add("")
    }
    foreach ($id in $singles.Keys) {
        $s = $singles[$id]
        $lines.Add("#### $id — $($s.title)")
        $lines.Add("")
        $lines.Add((Format-ScenarioStamp $s))
        $lines.Add("")
        if ($s.kind -eq "launch") { $lines.Add((Format-LaunchTable $s)) }
        elseif ($s.kind -eq "keys") { $lines.Add((Format-KeysTable $s)) }
        else { $lines.Add((Format-PlainTable $s)) }
        $lines.Add("")
    }
    return ($lines -join "`n").TrimEnd()
}

function Format-RunSummary($result) {
    $lines = New-Object System.Collections.Generic.List[string]
    foreach ($id in $result.scenarios.Keys) {
        $s = $result.scenarios[$id]
        $copy = [ordered]@{}
        foreach ($k in $s.Keys) { $copy[$k] = $s[$k] }
        $copy["run"] = $result.run
        $lines.Add("## $id — $($s.title)")
        $lines.Add((Format-ScenarioStamp $copy))
        if ($s.kind -eq "launch") { $lines.Add((Format-LaunchTable $s)) }
        elseif ($s.kind -eq "keys") { $lines.Add((Format-KeysTable $s)) }
        else { $lines.Add((Format-PlainTable $s)) }
        $lines.Add("")
    }
    return ($lines -join "`n")
}

# 保存する要約からは、小さい区間・回数・道具の側の時計の値を落とす（全部の値は out\perf の result.json にある）
function Select-SummaryMetrics($metrics) {
    $out = [ordered]@{}
    foreach ($key in $metrics.Keys) {
        $v = $metrics[$key]
        if ($key -match '/calls:|/postToDrawn$') { continue }
        if ($key -match '(^|/)span:' -and [double]$v.median -lt 0.1 -and [double]$v.p95 -lt 1.0) { continue }
        $out[$key] = $v
    }
    return $out
}

# 場面の id の並び。大きさ（1k・10k・1m）は数の大きさの順にする
function Get-ScenarioSortKey([string]$id) {
    return [regex]::Replace($id, '(\d+)([km]?)(?![a-z])', {
            param($match)
            $n = [long]$match.Groups[1].Value
            if ($match.Groups[2].Value -eq "k") { $n *= 1000 }
            if ($match.Groups[2].Value -eq "m") { $n *= 1000000 }
            return $n.ToString("D10")
        })
}

# docs/perf/summary.json に今回の場面を入れ替えて入れ、前の値との比較を出し、docs/performance.md の表を作り直す。
function Update-PerfSummary([string]$summaryPath, [string]$docPath, $result) {
    if (Test-Path -LiteralPath $summaryPath) { $summary = Read-ResultFile $summaryPath }
    else { $summary = [ordered]@{ schema = "nem-perf/1"; scenarios = [ordered]@{} } }

    $accepted = [ordered]@{ scenarios = [ordered]@{} }
    foreach ($id in $result.scenarios.Keys) {
        $s = $result.scenarios[$id]
        if ($s.batch.rejected) { Write-PerfLog "$id は採らない（負荷が高い）。要約は前のまま"; continue }
        if ($s.info.contaminated) { Write-PerfLog "$id は採らない（打鍵の数が合わない）。要約は前のまま"; continue }
        $accepted.scenarios[$id] = [ordered]@{ title = $s.title; group = $s.group; kind = $s.kind; run = $result.run; batch = $s.batch; info = $s.info; metrics = (Select-SummaryMetrics $s.metrics) }
    }
    $rows = Compare-Results $summary $accepted
    foreach ($id in $accepted.scenarios.Keys) { $summary.scenarios[$id] = $accepted.scenarios[$id] }
    foreach ($id in @($summary.scenarios.Keys)) { $summary.scenarios[$id].metrics = Select-SummaryMetrics $summary.scenarios[$id].metrics }
    Write-Utf8File $summaryPath (($summary | ConvertTo-Json -Depth 8 -Compress) -replace '\},"', "},`n`"")

    if (-not (Test-Path -LiteralPath $docPath)) { return }
    $doc = [System.IO.File]::ReadAllText($docPath, [System.Text.Encoding]::UTF8)
    $groups = [ordered]@{}
    foreach ($id in ($summary.scenarios.Keys | Sort-Object { Get-ScenarioSortKey $_ })) {
        $g = $summary.scenarios[$id].group
        if (-not $groups.Contains($g)) { $groups[$g] = [ordered]@{} }
        $groups[$g][$id] = $summary.scenarios[$id]
    }
    foreach ($g in $groups.Keys) {
        $begin = "<!-- perf:begin $g -->"; $end = "<!-- perf:end $g -->"
        $a = $doc.IndexOf($begin); $b = $doc.IndexOf($end)
        if ($a -lt 0 -or $b -lt $a) { Write-PerfLog "WARN: $docPath に $g の表の場所が無い"; continue }
        $body = Format-GroupBody $g $groups[$g]
        $doc = $doc.Substring(0, $a + $begin.Length) + "`n`n" + $body + "`n`n" + $doc.Substring($b)
    }
    # 前回（要約にあった値）との比較
    $begin = "<!-- perf:begin compare -->"; $end = "<!-- perf:end compare -->"
    $a = $doc.IndexOf($begin); $b = $doc.IndexOf($end)
    if ($a -ge 0 -and $b -gt $a -and $rows.Count -gt 0) {
        # 主な指標のうち、1 割以上かつ 1 ms 以上変わったものだけを出す
        $main = @($rows | Where-Object { $_.metric -match '/total$|/toDraw$|^again/(open\.toFirstDrawn|mark:(paint\.first|ready|paint\.firstAfterStartup))$' } |
            Where-Object { [Math]::Abs($_.after - $_.before) -ge 1.0 -and ($null -eq $_.changePercent -or [Math]::Abs($_.changePercent) -ge 10) })
        $text = "今回測った場面を、前に要約へ入れていた値と比べた（commit $($result.run.commit)、$($result.run.date)）。打鍵の「→描き始め」「→描き終わり」と起動の主な印のうち、1 割以上かつ 1 ms 以上変わったものだけを出す。"
        if ($main.Count -eq 0) { $body = $text + "`n`n変わったものは無い。" } else { $body = $text + "`n`n" + (Format-CompareTable $main -SummaryOnly) }
        if ($true) {
            $doc = $doc.Substring(0, $a + $begin.Length) + "`n`n" + $body + "`n`n" + $doc.Substring($b)
        }
    }
    Write-Utf8File $docPath $doc
}
