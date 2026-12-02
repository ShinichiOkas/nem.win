# JSON の文字列を、鍵を文字の順に並べた 1 行（空白なし）にそろえる（PowerShell 5.1 と 7 の ConvertFrom-Json の違いを避けて、自前で読む）。
# 比べるのは「鍵の順を問わない JSON が同じか」。読めなければ例外。
function ConvertTo-DCanonJson([string]$Json) {
    $script:cjS = $Json; $script:cjI = 0
    $v = Read-DJsonValue
    Skip-DJsonWs
    if ($script:cjI -ne $script:cjS.Length) { throw "JSON の後ろに余りがある: $Json" }
    Write-DJsonValue $v
}
function Skip-DJsonWs { while ($script:cjI -lt $script:cjS.Length -and [char]::IsWhiteSpace($script:cjS[$script:cjI])) { $script:cjI++ } }
function Read-DJsonValue {
    Skip-DJsonWs
    $s = $script:cjS; $i = $script:cjI
    if ($i -ge $s.Length) { throw "JSON が途中で終わる: $s" }
    $c = $s[$i]
    if ($c -eq '{') {
        $script:cjI++; $h = New-Object System.Collections.Hashtable ([System.StringComparer]::Ordinal)
        Skip-DJsonWs
        if ($s[$script:cjI] -eq '}') { $script:cjI++; return @{ t = "o"; v = $h } }
        while ($true) {
            Skip-DJsonWs; $k = (Read-DJsonValue); if ($k.t -ne "s") { throw "JSON の鍵が文字列でない: $s" }
            Skip-DJsonWs; if ($s[$script:cjI] -ne ':') { throw "JSON に : が無い: $s" }; $script:cjI++
            $h[$k.v] = Read-DJsonValue
            Skip-DJsonWs
            if ($s[$script:cjI] -eq ',') { $script:cjI++; continue }
            if ($s[$script:cjI] -eq '}') { $script:cjI++; break }
            throw "JSON の物の区切りが不正: $s"
        }
        return @{ t = "o"; v = $h }
    }
    if ($c -eq '[') {
        $script:cjI++; $a = New-Object System.Collections.ArrayList
        Skip-DJsonWs
        if ($s[$script:cjI] -eq ']') { $script:cjI++; return @{ t = "a"; v = $a } }
        while ($true) {
            [void]$a.Add((Read-DJsonValue)); Skip-DJsonWs
            if ($s[$script:cjI] -eq ',') { $script:cjI++; continue }
            if ($s[$script:cjI] -eq ']') { $script:cjI++; break }
            throw "JSON の配列の区切りが不正: $s"
        }
        return @{ t = "a"; v = $a }
    }
    if ($c -eq '"') {
        $sb = New-Object System.Text.StringBuilder; $i++
        while ($i -lt $s.Length -and $s[$i] -ne '"') {
            if ($s[$i] -eq '\') {
                $i++; $e = $s[$i]
                switch ($e) { 'n' { [void]$sb.Append("`n") } 't' { [void]$sb.Append("`t") } 'r' { [void]$sb.Append("`r") } 'b' { [void]$sb.Append([char]8) } 'f' { [void]$sb.Append([char]12) }
                    'u' { [void]$sb.Append([char][Convert]::ToInt32($s.Substring($i + 1, 4), 16)); $i += 4 }
                    default { [void]$sb.Append($e) } }
            } else { [void]$sb.Append($s[$i]) }
            $i++
        }
        $script:cjI = $i + 1
        return @{ t = "s"; v = $sb.ToString() }
    }
    $m = [regex]::Match($s.Substring($i), '^(-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?|true|false|null)')
    if (-not $m.Success) { throw "JSON の値が読めない（位置 $i）: $s" }
    $script:cjI = $i + $m.Length
    return @{ t = "p"; v = $m.Value }
}
function Write-DJsonValue($n) {
    switch ($n.t) {
        "o" { "{" + ((@($n.v.Keys | Sort-Object { $_ } -CaseSensitive) | ForEach-Object { (Write-DJsonString $_) + ":" + (Write-DJsonValue $n.v[$_]) }) -join ",") + "}" }
        "a" { "[" + ((@($n.v) | ForEach-Object { Write-DJsonValue $_ }) -join ",") + "]" }
        "s" { Write-DJsonString $n.v }
        default { $n.v }
    }
}
function Write-DJsonString([string]$s) {
    $sb = New-Object System.Text.StringBuilder; [void]$sb.Append('"')
    foreach ($ch in $s.ToCharArray()) {
        $c = [int]$ch
        if ($ch -eq '"') { [void]$sb.Append('\"') } elseif ($ch -eq '\') { [void]$sb.Append('\\') }
        elseif ($c -lt 32) { [void]$sb.Append(('\u{0:x4}' -f $c)) } else { [void]$sb.Append($ch) }
    }
    [void]$sb.Append('"'); $sb.ToString()
}
