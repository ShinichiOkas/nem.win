# 割り当ての宣言（built-in の bindings.js）の確かめ（docs/spec/ad1-commands.md §5.5 の 5・7）: nem.exe と nem-resources を隔離の置き場へ写し、
#   ⑴ そのまま起動: 起動の誤りが出ない・describe-key の *Help* に「定義した場所: built-in: bindings.js」が出る
#   ⑵ bindings.js を抜いた資源で起動: エコーに起動の誤り（「built-in の宣言（bindings.js）を読めない」）が出る（packages.js の <f1> P が global に
#      1 行入っても出る。global が空かでは決めない）
#   ⑶ bindings.js の構文が壊れた資源で起動: 同じ誤りが出る
#   ⑷ 利用者の init.js が付けた割り当ての「定義した場所」は init.js
#   ⑸ 顔の既定の宣言（built-in の faces.js。ad1-commands §5.5 の 5）: faces.js を抜いた・壊した資源で起動すると、エコーに起動の誤り
#      （「built-in の宣言（faces.js）を読めない」）が出る。bindings.js の誤りとは別に数える（faces.js だけ抜いても M-x は効く）
# 利用者の ~/.nem は読まない・書かない（NEM_HOME・USERPROFILE・LOCALAPPDATA を out\ の下へ向ける）。クリップボード・OS への登録・窓には触れない。
#   pwsh -NoProfile -File scripts\bindings-test.ps1 [-Exe build\nem.exe]
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$repo = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$work = Join-Path $repo ("out\bindings-test-" + $PID)
New-Item -ItemType Directory -Force -Path $work | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
. (Join-Path $PSScriptRoot "lock.ps1")
. (Join-Path $PSScriptRoot "lib\drive-judge.ps1")   # drive の終了コード・step-error を失敗にする（#122）
. (Join-Path $PSScriptRoot "webview-profile.ps1")

$script:fail = 0
function Check([string]$name, [bool]$ok, [string]$detail = "") {
    if (-not $ok) { $script:fail++; Write-Host "FAIL $name $detail" }
}
function Write-Text([string]$path, [string]$text) {
    New-Item -ItemType Directory -Force -Path (Split-Path $path -Parent) | Out-Null
    [System.IO.File]::WriteAllText($path, $text, $utf8)
}

# 場面 1 つ: exe と nem-resources の写し（scripts\bindings.js を $mutate が抜く・壊す）と、隔離の NEM_HOME・LOCALAPPDATA
function New-Scene([string]$name, [scriptblock]$mutate = $null, [string]$initJs = "") {
    $d = Join-Path $work $name
    $bin = Join-Path $d "bin"
    New-Item -ItemType Directory -Force -Path $bin, (Join-Path $d "home\scripts"), (Join-Path $d "local") | Out-Null
    Copy-Item -LiteralPath $Exe -Destination (Join-Path $bin "nem.exe")
    $srcRes = Join-Path (Split-Path $Exe -Parent) "nem-resources"
    Copy-Item -LiteralPath $srcRes -Destination (Join-Path $bin "nem-resources") -Recurse
    if ($mutate) { & $mutate (Join-Path $bin "nem-resources\scripts") }
    if ($initJs) { Write-Text (Join-Path $d "home\init.js") $initJs }
    if (-not $script:tplDone) { $script:tpl = Get-NemWebViewTemplate -Exe $Exe -Repo $repo; $script:tplDone = $true }
    Copy-NemWebViewProfile -Template $script:tpl -LocalDir (Join-Path $d "local")
    return $d
}

function Invoke-Drive([string]$dir, [string[]]$lines) {
    $scriptFile = Join-Path $dir "script.txt"
    $outFile = Join-Path $dir "out.txt"
    Write-Text $scriptFile (($lines -join "`n") + "`n")
    $envs = @{ NEM_HOME = (Join-Path $dir "home"); USERPROFILE = $dir; LOCALAPPDATA = (Join-Path $dir "local"); NEM_NO_SHELL_REGISTER = "1"
        NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1" }
    $saved = @{}
    $lock = Enter-NemLock
    try {
        foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
        $a = @("--drive", ('"' + $scriptFile + '"'), ('"' + $outFile + '"'))
        $p = Start-Process -FilePath (Join-Path $dir "bin\nem.exe") -ArgumentList $a -WorkingDirectory $dir -PassThru -WindowStyle Hidden
        $null = $p.Handle
        if (-not $p.WaitForExit(120000)) { $p.Kill(); $p.WaitForExit(5000) | Out-Null; Write-Host "FAIL timeout"; $script:fail++; throw "nem --drive が時間切れ（応答しない exe。以降の場面を中止して失敗にする）" }
        $driveCode = if ($p.HasExited) { $p.ExitCode } else { $null }
    } finally {
        Exit-NemLock $lock
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    }
    if (-not (Test-Path -LiteralPath $outFile)) { return "" }
    $text = [System.IO.File]::ReadAllText($outFile, [System.Text.Encoding]::UTF8)
    foreach ($dp in @(Get-DriveRawProblems -Out $text -Code $driveCode)) { Write-Host "FAIL drive: $dp"; $script:fail++ }   # 終了コード・step-error・key-error（#122）
    return ($text -replace "\\ *(\{[^}]*\})?[ ]*\r?\n\| ", "")   # 折り返しの印を戻す
}

$kErr = "built-in の宣言（bindings.js）を読めない"
$kErrFaces = "built-in の宣言（faces.js）を読めない"
# キー C-f を <f1> k で引く（*Help* に定義した場所を出す）。M-x を打つ（宣言が無ければ「M-x is undefined」）
$probe = @("dump", "key <f1>", "key k", "key C-f", "key C-x", "key o", "key C-x", "key 1", "dump")   # *Help* を窓いっぱいにして全文を見る
$probeNoDecl = @("dump", "key M-x", "dump")
try {
    Write-Host "[bindings] ok（そのまま起動）"
    $d = New-Scene "ok"
    $out = Invoke-Drive $d $probe
    Check "ok.no-startup-error" (-not $out.Contains($kErr)) "宣言が読めたのに起動の誤りが出ている"
    Check "ok.no-faces-error" (-not $out.Contains($kErrFaces)) "顔の宣言が読めたのに起動の誤りが出ている"
    Check "ok.describe-key-origin" $out.Contains("定義した場所: built-in: bindings.js") "describe-key に定義した場所が無い"
    Check "ok.describes-forward-char" $out.Contains("| forward-char") "C-f の割り当てが引けない"

    # 起動前の打鍵: 台本の最初の dump を待たずに打鍵を積む（コアが起動の JS を読んでいる間に Inbox に積まれ、読み終えた後に順に流れる。
    # Inbox::takeJs は JS の答えだけを取り、打鍵は列に残す。落とさない・順序を保つ。ad1-commands §5.5 の 8）
    Write-Host "[bindings] queue（起動の JS の読み込み中に積んだ打鍵）"
    $d = New-Scene "queue"
    $out = Invoke-Drive $d @("key <f1>", "key k", "key C-f", "key C-x", "key o", "key C-x", "key 1", "dump")
    Check "queue.describe-key-origin" $out.Contains("定義した場所: built-in: bindings.js") "起動前に積んだ打鍵が宣言の後に効かない"

    Write-Host "[bindings] missing（bindings.js を抜いた資源）"
    $d = New-Scene "missing" { param($s) Remove-Item -LiteralPath (Join-Path $s "bindings.js") -Force }
    $out = Invoke-Drive $d $probeNoDecl
    Check "missing.startup-error" $out.Contains($kErr) "bindings.js が無いのに起動の誤りが出ない（packages.js の <f1> P が global に 1 行入る。global が空かでは決められない）"
    Check "missing.no-bindings" $out.Contains("M-x is undefined") "宣言が無いのに M-x が効く（コアに表が残っている）"

    Write-Host "[bindings] broken（bindings.js の構文が壊れた資源）"
    $d = New-Scene "broken" { param($s) Write-Text (Join-Path $s "bindings.js") "this is a syntax error (`n" }
    $out = Invoke-Drive $d $probeNoDecl
    Check "broken.startup-error" $out.Contains($kErr) "bindings.js が壊れているのに起動の誤りが出ない"
    Check "broken.js-error-kept" $out.Contains("JS の読み込みで誤り: bindings.js:") "JS の読み込みの誤りも出す（原因が分かる）"

    Write-Host "[bindings] faces-missing（faces.js を抜いた資源）"
    $d = New-Scene "faces-missing" { param($s) Remove-Item -LiteralPath (Join-Path $s "faces.js") -Force }
    $out = Invoke-Drive $d $probeNoDecl
    Check "faces-missing.startup-error" $out.Contains($kErrFaces) "faces.js が無いのに起動の誤りが出ない"
    Check "faces-missing.keys-still" (-not $out.Contains($kErr) -and -not $out.Contains("M-x is undefined")) "faces.js が無いだけで bindings.js の宣言まで壊れている"

    Write-Host "[bindings] faces-broken（faces.js の構文が壊れた資源）"
    $d = New-Scene "faces-broken" { param($s) Write-Text (Join-Path $s "faces.js") "this is a syntax error (`n" }
    $out = Invoke-Drive $d $probeNoDecl
    Check "faces-broken.startup-error" $out.Contains($kErrFaces) "faces.js が壊れているのに起動の誤りが出ない"
    Check "faces-broken.js-error-kept" $out.Contains("JS の読み込みで誤り: faces.js:") "JS の読み込みの誤りも出す（原因が分かる）"

    Write-Host "[bindings] init（init.js の nem.bindKey の定義した場所）"
    $d = New-Scene "init" $null "nem.bindKey('C-c z', 'forward-char');`n"
    $out = Invoke-Drive $d @("dump", "key <f1>", "key k", "key C-c", "key z", "key C-x", "key o", "key C-x", "key 1", "dump")
    Check "init.origin" $out.Contains("定義した場所: init.js") "init.js の割り当ての定義した場所が init.js でない"
    Check "init.no-startup-error" (-not $out.Contains($kErr)) "init.js の割り当てで起動の誤りが出ている"
} finally {
    $null = Remove-NemTree $work
}
if ($script:fail -gt 0) { Write-Host "[bindings] FAIL $($script:fail) 件"; exit 1 }
Write-Host "[bindings] OK"
exit 0
