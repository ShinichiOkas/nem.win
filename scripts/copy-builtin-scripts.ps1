# built-in の JS を、nem.mac の blob と 1 バイトも違わない形で写す。この PC の git は core.autocrlf=true で submodule を CRLF に
# 展開するので、ファイルをそのまま写すと改行が Mac と違う。CR LF を LF にした中身が HEAD の blob と一致する時だけ LF で書く。
# 一致しない物（手で直した物・git が使えない場合）は、あるファイルのままのバイトで写す。
#   . (Join-Path $PSScriptRoot "copy-builtin-scripts.ps1")
#   Copy-NemBuiltinScripts <external\nem.mac> <置き先の scripts>      … 写して、blob と違う物の名前を返す（無ければ何も返さない）
# nem.win が足した built-in の JS は resources\scripts\ に置く。Copy-NemBuiltinScripts が一緒に、バイトを変えずに写す。nem.mac の built-in と
# 同じ名前の物があれば、何も写さずに失敗にする。
$script:NemWinScriptsDir = Join-Path (Split-Path $PSScriptRoot -Parent) "resources\scripts"
# nem.mac の側の置き場は今も Resources/modes（nem.mac のリポジトリの事実。nem.mac も scripts へ改める必須の対応は docs/spec-sync.md S-79）。
# 写すのは nem.win の配布の nem-resources\scripts へで、nem.mac の名前が変わったら下の 2 か所（Get-NemBuiltinBlobs・Copy-NemBuiltinScripts の Resources/modes）だけ直す。
function Get-NemWinBuiltinScripts { @(Get-ChildItem -LiteralPath $script:NemWinScriptsDir -File -Filter "*.js" -ErrorAction SilentlyContinue) }
function Get-NemBlobId([byte[]]$bytes) {
    $header = [System.Text.Encoding]::ASCII.GetBytes("blob $($bytes.Length)`0")
    $all = New-Object byte[] ($header.Length + $bytes.Length)
    [System.Array]::Copy($header, 0, $all, 0, $header.Length)
    [System.Array]::Copy($bytes, 0, $all, $header.Length, $bytes.Length)
    $sha = [System.Security.Cryptography.SHA1]::Create()
    try { return ([System.BitConverter]::ToString($sha.ComputeHash($all))).Replace("-", "").ToLowerInvariant() } finally { $sha.Dispose() }
}
function Get-NemBuiltinBlobs([string]$submodule) {
    $blobs = @{}
    try {
        foreach ($line in @(& git -C $submodule ls-tree HEAD "Resources/modes/")) {
            if ($line -match '^\d+ blob ([0-9a-f]{40})\t(.+)$') { $blobs[(Split-Path $Matches[2] -Leaf)] = $Matches[1] }
        }
    } catch { }
    return $blobs
}
function Copy-NemBuiltinScripts([string]$submodule, [string]$destination) {
    $blobs = Get-NemBuiltinBlobs $submodule
    $macFiles = @(Get-ChildItem -LiteralPath (Join-Path $submodule "Resources\modes") -File -Filter "*.js")
    $ownFiles = @(Get-NemWinBuiltinScripts)
    foreach ($own in $ownFiles) {
        if (@($macFiles | Where-Object { $_.Name -eq $own.Name }).Count) { throw "resources\scripts\$($own.Name) は nem.mac の built-in と同じ名前（どちらかを変える）" }
    }
    foreach ($file in $macFiles) {
        $raw = [System.IO.File]::ReadAllBytes($file.FullName)
        $lf = New-Object System.Collections.Generic.List[byte] ($raw.Length)
        for ($i = 0; $i -lt $raw.Length; $i++) {
            if ($raw[$i] -eq 13 -and ($i + 1) -lt $raw.Length -and $raw[$i + 1] -eq 10) { continue }
            $lf.Add($raw[$i])
        }
        $bytes = $lf.ToArray()
        $same = $blobs.ContainsKey($file.Name) -and (Get-NemBlobId $bytes) -eq $blobs[$file.Name]
        if (-not $same) {
            $bytes = $raw
            if (-not ($blobs.ContainsKey($file.Name) -and (Get-NemBlobId $raw) -eq $blobs[$file.Name])) { $file.Name }
        }
        [System.IO.File]::WriteAllBytes((Join-Path $destination $file.Name), $bytes)
    }
    foreach ($own in $ownFiles) {
        [System.IO.File]::WriteAllBytes((Join-Path $destination $own.Name), [System.IO.File]::ReadAllBytes($own.FullName))
    }
}

# 前の版の台本が置いた nem-resources\modes（今は scripts に一本化）を片付ける。$knownNames は前の台本が置いた名前（目録や今の built-in の名前）。
# 新しい置き場へは Copy-NemBuiltinScripts が先に写してある前提で、同じ名前の物が scripts に有る時だけ旧い物を消す（移した後に消す）。
# 見知らぬ物（名前が知られていない・scripts に無い）は消さず、残した名前を返す。何も残らなければ modes フォルダごと消す。
function Remove-LegacyModesDir([string]$resourceDir, [string[]]$knownNames) {
    $old = Join-Path $resourceDir "modes"
    if (-not (Test-Path -LiteralPath $old -PathType Container)) { return }
    $new = Join-Path $resourceDir "scripts"
    foreach ($f in @(Get-ChildItem -LiteralPath $old -Force)) {
        if (-not $f.PSIsContainer -and $knownNames -contains $f.Name -and (Test-Path -LiteralPath (Join-Path $new $f.Name) -PathType Leaf)) {
            Remove-Item -LiteralPath $f.FullName -Force
        }
    }
    $left = @(Get-ChildItem -LiteralPath $old -Force)
    if ($left.Count -eq 0) { Remove-Item -LiteralPath $old -Force; return }
    $left | ForEach-Object { $_.Name }
}
