# 試験の隔離環境用: 暖めた WebView2 の利用者データ（プロファイル）の雛形を作り、場面ごとの LOCALAPPDATA へ写す。
# 理由（issue #72）: 空のプロファイルでの nem の初回起動（WebView2 の初期化）は、HDD（S:）が混んでいると 25〜45 秒かかり、
# 本体の JS の応答の時間切れ（30 秒）を超えて「JS が使えない」になる。暖めたプロファイルなら 1〜3 秒。場面ごとに空から始めない。
#   . (Join-Path $PSScriptRoot "webview-profile.ps1")
#   $tpl = Get-NemWebViewTemplate -Exe $Exe -Repo $repo       # 1 回だけ暖める（ランタイムの版ごと・out\webview2-template\<版>）
#   Copy-NemWebViewProfile -Template $tpl -LocalDir "<隔離の local>"
. (Join-Path $PSScriptRoot "lib\remove-nem-tree.ps1")   # Remove-NemTree（junction を残したまま木を消さない）
function Get-NemWebViewRuntimeVersion {
    $k = "HKLM:\SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"
    $v = (Get-ItemProperty -Path $k -ErrorAction SilentlyContinue).pv
    if ($v) { return $v } else { return "unknown" }
}
function Get-NemWebViewTemplate([string]$Exe, [string]$Repo) {
    # 雛形を使わない印（NEM_NO_WEBVIEW_TEMPLATE=1。tests\regress-exe が、眠り続ける偽の exe で入口を走らせるときに付ける。雛形が無い作業ツリーでは、偽の exe で暖めようとして 180 秒 x 3 回待ち、
    # 「上限の時間内に失敗になる」の確かめが、雛形の有無で揺れた）。付けると空のプロファイルで走る（呼ぶ側は $null を受ける）
    if ($env:NEM_NO_WEBVIEW_TEMPLATE -eq "1") { return $null }
    $root = Join-Path $Repo ("out\webview2-template\" + (Get-NemWebViewRuntimeVersion))
    $ready = Join-Path $root "ready"
    if (Test-Path -LiteralPath $ready) { return $root }
    $mutex = New-Object System.Threading.Mutex($false, "Global\nem-win-webview-template")
    try {
        try { $got = $mutex.WaitOne(600000) } catch [System.Threading.AbandonedMutexException] { $got = $true }
        if (-not $got) { Write-Host "[webview-profile] WARN: 雛形の順番待ちが時間切れ"; return $null }
        if (Test-Path -LiteralPath $ready) { return $root }   # 待つ間に別の人が作った
        if (Test-Path -LiteralPath $root) { $null = Remove-NemTree $root }
        $local = Join-Path $root "local"
        $home1 = Join-Path $root "home"
        New-Item -ItemType Directory -Force -Path (Join-Path $home1 "scripts"), $local | Out-Null
        $script = Join-Path $root "script.txt"
        $outFile = Join-Path $root "out.txt"
        [System.IO.File]::WriteAllText($script, "dump`n", (New-Object System.Text.UTF8Encoding($false)))
        $envs = @{ NEM_HOME = $home1; USERPROFILE = $root; LOCALAPPDATA = $local; NEM_NO_SHELL_REGISTER = "1"
            NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1" }
        $ok = $false
        for ($try = 1; $try -le 3 -and -not $ok; $try++) {
            if (Test-Path -LiteralPath $outFile) { Remove-Item -LiteralPath $outFile -Force }
            $lock = Enter-NemLock
            $saved = @{}
            try {
                foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
                $p = Start-Process -FilePath $Exe -ArgumentList @("--drive", ('"' + $script + '"'), ('"' + $outFile + '"')) -WorkingDirectory $root -PassThru -WindowStyle Hidden
                $null = $p.Handle
                if (-not $p.WaitForExit(180000)) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }
            } finally {
                Exit-NemLock $lock
                foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
            }
            # 成功 = 台本が最後まで走り、JS の時間切れ・読み込みの誤りが無い（失敗しても、プロファイルは先へ進んでいる。もう 1 回回す）
            if (Test-Path -LiteralPath $outFile) {
                $t = [System.IO.File]::ReadAllText($outFile, [System.Text.Encoding]::UTF8)
                if ($t.Contains("beeps:") -and -not $t.Contains("時間切れ") -and -not $t.Contains("JS の読み込みで誤り")) { $ok = $true }
            }
        }
        if (-not $ok) { Write-Host "[webview-profile] WARN: 暖め直しても JS が起きない（場面は空のプロファイルで走る）"; return $null }
        # nem の終了後も WebView2 のブラウザのプロセスが少しの間プロファイルを握る。離すまで待ってから「できた」にする（写しの失敗を防ぐ）
        $deadline = (Get-Date).AddSeconds(60)
        while ((Get-Date) -lt $deadline) {
            $held = @(Get-CimInstance Win32_Process -Filter "Name = 'msedgewebview2.exe'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -and $_.CommandLine.Contains($local) })
            if ($held.Count -eq 0) { break }
            Start-Sleep -Milliseconds 500
        }
        Set-Content -LiteralPath $ready -Value (Get-Date -Format o)
        return $root
    } finally {
        if ($got) { $mutex.ReleaseMutex() }
    }
}
function Copy-NemWebViewProfile([string]$Template, [string]$LocalDir) {
    if (-not $Template) { return }
    $src = Join-Path $Template "local"
    if (-not (Test-Path -LiteralPath $src)) { return }
    New-Item -ItemType Directory -Force -Path $LocalDir | Out-Null
    Copy-Item -Path (Join-Path $src "*") -Destination $LocalDir -Recurse -Force
}
