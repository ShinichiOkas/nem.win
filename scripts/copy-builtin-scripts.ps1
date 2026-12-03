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
# git を起こして標準出力のバイトを取る（サブモジュールの中の git。親の GIT_* は消す）
function Invoke-NemGitBytes([string]$Dir, [string[]]$GitArgs) {
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = "git"
    $psi.WorkingDirectory = $Dir
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    foreach ($k in @("GIT_INDEX_FILE", "GIT_DIR", "GIT_WORK_TREE", "GIT_PREFIX", "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES")) {
        if ($psi.EnvironmentVariables.ContainsKey($k)) { $psi.EnvironmentVariables.Remove($k) }
    }
    $psi.Arguments = ($GitArgs | ForEach-Object { if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ } }) -join " "
    $p = [System.Diagnostics.Process]::Start($psi)
    $errTask = $p.StandardError.ReadToEndAsync()
    $ms = New-Object System.IO.MemoryStream
    $p.StandardOutput.BaseStream.CopyTo($ms)
    $p.WaitForExit()
    [pscustomobject]@{ Code = $p.ExitCode; Bytes = $ms.ToArray(); Err = $errTask.Result }
}
# built-in の JS の出どころは、サブモジュール external\nem.mac の「pin」（nem.win の index にあるコミット）の git オブジェクト。作業ツリーも HEAD も読まない。
# docs\spec（sync-spec.ps1）・exe のソースと同じ pin に結ぶため（git pull は submodule の作業ツリーを動かさず、古い作業ツリーの bindings.js が新しい exe に
# 載って起動の誤りになった）。pin の 40 桁を返す。pin が取れない・サブモジュールが空・pin のコミットが手元に無いときは throw する
function Get-NemSubmodulePin([string]$submodule) {
    $submodule = $submodule.TrimEnd('\', '/')
    $super = Split-Path (Split-Path $submodule -Parent) -Parent
    $rel = "external/" + (Split-Path $submodule -Leaf)
    $r = Invoke-NemGitBytes $super @("ls-files", "-s", "-z", "--", $rel)
    $pin = $null
    foreach ($e in [System.Text.Encoding]::UTF8.GetString($r.Bytes).Split([char]0)) { if ($e -match '^160000 ([0-9a-f]{40}) 0\t') { $pin = $Matches[1] } }
    if (-not $pin) { throw "index に $rel のサブモジュール（pin）が無い" }
    if (-not (Test-Path -LiteralPath (Join-Path $submodule ".git"))) { throw "サブモジュール $submodule が空（未取得）。git submodule update --init external/nem.mac を流す（install.bat でも可）" }
    $c = Invoke-NemGitBytes $submodule @("cat-file", "-e", "$pin^{commit}")
    if ($c.Code -ne 0) { throw "pin $($pin.Substring(0, 7)) のコミットが $submodule に無い。git submodule update --init external/nem.mac を流す（取り込みが要る）" }
    return $pin
}
# pin の Resources/modes/ の blob（名前 -> blob の SHA-1）
function Get-NemBuiltinBlobs([string]$submodule) {
    $pin = Get-NemSubmodulePin $submodule
    $blobs = @{}
    $r = Invoke-NemGitBytes $submodule @("ls-tree", $pin, "Resources/modes/")
    foreach ($line in [System.Text.Encoding]::UTF8.GetString($r.Bytes).Split("`n")) {
        if ($line -match '^\d+ blob ([0-9a-f]{40})\t(.+?)\r?$') { $blobs[(Split-Path $Matches[2] -Leaf)] = $Matches[1] }
    }
    return $blobs
}
# 作業ツリーの HEAD が pin と違うとき、その旨の 1 行を返す（違わなければ空）。使うのは pin の物（作業ツリーは見ない）
function Get-NemSubmoduleDriftNote([string]$submodule) {
    $pin = Get-NemSubmodulePin $submodule
    $h = Invoke-NemGitBytes $submodule @("rev-parse", "HEAD")
    $head = [System.Text.Encoding]::UTF8.GetString($h.Bytes).Trim()
    if ($head -and $head -ne $pin) { return "external\nem.mac の作業ツリー $($head.Substring(0, 7)) は pin $($pin.Substring(0, 7)) と違う（built-in の JS は pin の物を使う。作業ツリーを合わせるなら git submodule update --init external/nem.mac）" }
    return ""
}
# 置き先の scripts にある、pin にも resources\scripts にも無い古い .js（上流で消えた・名前が変わった物）を消す。消した名前を返す。
# 使うのはビルドの置き場（build\nem-resources\scripts）と起動版の置き場（out\nem）。利用者の置き場（install.ps1）は目録で扱う
function Remove-NemStaleBuiltinScripts([string]$submodule, [string]$destination) {
    $keep = @((Get-NemBuiltinBlobs $submodule).Keys) + @(Get-NemWinBuiltinScripts | ForEach-Object { $_.Name })
    foreach ($old in @(Get-ChildItem -LiteralPath $destination -File -Filter "*.js" -ErrorAction SilentlyContinue | Where-Object { $keep -notcontains $_.Name })) {
        Remove-Item -LiteralPath $old.FullName -Force
        $old.Name
    }
}
function Copy-NemBuiltinScripts([string]$submodule, [string]$destination) {
    $blobs = Get-NemBuiltinBlobs $submodule
    $macNames = @($blobs.Keys | Where-Object { $_ -like "*.js" })
    $ownFiles = @(Get-NemWinBuiltinScripts)
    foreach ($own in $ownFiles) {
        if ($macNames -contains $own.Name) { throw "resources\scripts\$($own.Name) は nem.mac の built-in と同じ名前（どちらかを変える）" }
    }
    foreach ($name in $macNames) {
        $r = Invoke-NemGitBytes $submodule @("cat-file", "blob", $blobs[$name])
        if ($r.Code -ne 0 -or (Get-NemBlobId $r.Bytes) -ne $blobs[$name]) { throw "pin の $name の blob $($blobs[$name].Substring(0, 7)) を読めない" }
        [System.IO.File]::WriteAllBytes((Join-Path $destination $name), $r.Bytes)   # blob のバイトそのまま（改行の設定に左右されない）
    }
    foreach ($own in $ownFiles) {
        [System.IO.File]::WriteAllBytes((Join-Path $destination $own.Name), [System.IO.File]::ReadAllBytes($own.FullName))
    }
}

# 前の版の台本が置いた nem-resources\modes（今は scripts に一本化）を片付ける。$knownNames は前の台本が置いた名前（目録や今の built-in の名前）。
# 新しい置き場へは Copy-NemBuiltinScripts が先に写してある前提（移した後に消す）。名前が知られている物は、scripts に同じ名前が有っても（置き換えた）
# 上流で無くなっていても（古い物）消す。
# 見知らぬ物（名前が知られていない・scripts に無い）は消さず、残した名前を返す。何も残らなければ modes フォルダごと消す。
function Remove-LegacyModesDir([string]$resourceDir, [string[]]$knownNames) {
    $old = Join-Path $resourceDir "modes"
    if (-not (Test-Path -LiteralPath $old -PathType Container)) { return }
    foreach ($f in @(Get-ChildItem -LiteralPath $old -Force)) {
        if (-not $f.PSIsContainer -and $knownNames -contains $f.Name) {
            Remove-Item -LiteralPath $f.FullName -Force
        }
    }
    $left = @(Get-ChildItem -LiteralPath $old -Force)
    if ($left.Count -eq 0) { Remove-Item -LiteralPath $old -Force; return }
    $left | ForEach-Object { $_.Name }
}
