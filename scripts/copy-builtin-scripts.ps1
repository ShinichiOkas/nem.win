# 同梱の JS を、nem.mac の blob と 1 バイトも違わない形で写す。この PC の git は core.autocrlf=true で submodule を CRLF に
# 展開するので、ファイルをそのまま写すと改行が Mac と違う。CR LF を LF にした中身が HEAD の blob と一致する時だけ LF で書く。
# 一致しない物（手で直した物・git が使えない場合）は、あるファイルのままのバイトで写す。
#   . (Join-Path $PSScriptRoot "copy-modes.ps1")
#   Copy-NemModes <external\nem.mac> <置き先の modes>      … 写して、blob と違う物の名前を返す（無ければ何も返さない）
# nem.win が足した同梱の JS は根の modes\ に置く。Copy-NemModes が一緒に、バイトを変えずに写す。nem.mac の同梱と
# 同じ名前の物があれば、何も写さずに失敗にする。
$script:NemWinModesDir = Join-Path (Split-Path $PSScriptRoot -Parent) "modes"
function Get-NemWinModeFiles { @(Get-ChildItem -LiteralPath $script:NemWinModesDir -File -Filter "*.js" -ErrorAction SilentlyContinue) }
function Get-NemBlobId([byte[]]$bytes) {
    $header = [System.Text.Encoding]::ASCII.GetBytes("blob $($bytes.Length)`0")
    $all = New-Object byte[] ($header.Length + $bytes.Length)
    [System.Array]::Copy($header, 0, $all, 0, $header.Length)
    [System.Array]::Copy($bytes, 0, $all, $header.Length, $bytes.Length)
    $sha = [System.Security.Cryptography.SHA1]::Create()
    try { return ([System.BitConverter]::ToString($sha.ComputeHash($all))).Replace("-", "").ToLowerInvariant() } finally { $sha.Dispose() }
}
function Get-NemModeBlobs([string]$submodule) {
    $blobs = @{}
    try {
        foreach ($line in @(& git -C $submodule ls-tree HEAD "Resources/modes/")) {
            if ($line -match '^\d+ blob ([0-9a-f]{40})\t(.+)$') { $blobs[(Split-Path $Matches[2] -Leaf)] = $Matches[1] }
        }
    } catch { }
    return $blobs
}
function Copy-NemModes([string]$submodule, [string]$destination) {
    $blobs = Get-NemModeBlobs $submodule
    $macFiles = @(Get-ChildItem -LiteralPath (Join-Path $submodule "Resources\modes") -File -Filter "*.js")
    $ownFiles = @(Get-NemWinModeFiles)
    foreach ($own in $ownFiles) {
        if (@($macFiles | Where-Object { $_.Name -eq $own.Name }).Count) { throw "modes\$($own.Name) は nem.mac の同梱と同じ名前（どちらかを変える）" }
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
