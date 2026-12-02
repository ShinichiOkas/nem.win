# nem.generate の見た目（送信のエコーと *Generate* の記録）を画面の外の窓で撮る。偽の提供元（127.0.0.1 だけ）を使い、前面もキー入力も取らない。
# 合否は出さない。出た絵を目で見て確かめる。pwsh 7 で走らせる。
#   pwsh -File tests\generate\capture.ps1 [-Exe build\nem.exe] [-Out <出力>] [-Themes light,dark]
param(
    [string]$Exe = "",
    [string]$Out = "",
    [string[]]$Themes = @("light", "dark"),
    [int]$Seconds = 7
)
$ErrorActionPreference = "Stop"
$Themes = @($Themes | ForEach-Object { $_ -split "," } | Where-Object { $_ })
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if (-not $Out) { $Out = Join-Path $repo "build\capture-generate" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path -LiteralPath $Out).Path
$utf8 = New-Object System.Text.UTF8Encoding($false)
. (Join-Path $repo "scripts\lock.ps1")
Add-Type -AssemblyName System.Drawing

$reply = '{"model":"fake-model","message":{"role":"assistant","content":"hello"},"done":true,"done_reason":"stop","prompt_eval_count":12,"eval_count":3}'
$replies = '{"/localhost/api/chat":[{"body":' + $reply + '},{"hold":true,"body":{}},{"hold":true,"body":{}}]}'
$cases = @(
    @{ name = "echo"; init = 'nem.generate({provider:"ollama",model:"fake-model",tag:"a",system:"sys",messages:[{role:"user",content:"日本語のテスト"}]}).catch(function(){});' }
    @{ name = "log"; init = 'nem.generate({provider:"ollama",model:"fake-model",tag:"a",messages:[{role:"user",content:"hello"}]}).then(function(){ nem.generate({provider:"ollama",model:"fake-model",tag:"b",messages:[{role:"user",content:"second"}]}).catch(function(){}); nem.setTimeout(function(){ nem.cancelGenerate("b"); nem.call("switch-to-buffer",{name:"*Generate*"}); }, 300); });' }
)
foreach ($c in $cases) {
    foreach ($theme in $Themes) {
        $name = "{0}-{1}" -f $c.name, $theme
        $tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-gshot-{0}-{1}" -f $PID, $name)
        New-Item -ItemType Directory -Force -Path (Join-Path $tmp "nemhome"), (Join-Path $tmp "local") | Out-Null
        [System.IO.File]::WriteAllText((Join-Path $tmp "nemhome\init.js"), $c.init, $utf8)
        [System.IO.File]::WriteAllText((Join-Path $tmp "replies.json"), $replies, $utf8)
        $server = Start-Process -FilePath "python" -ArgumentList "-I", "`"$(Join-Path $PSScriptRoot 'fake\fake_provider.py')`"", "`"$(Join-Path $tmp 'replies.json')`"", "`"$(Join-Path $tmp 'req.jsonl')`"", "`"$(Join-Path $tmp 'port.txt')`"" -PassThru -WindowStyle Hidden
        $until = (Get-Date).AddSeconds(15)
        while (-not (Test-Path -LiteralPath (Join-Path $tmp "port.txt")) -and (Get-Date) -lt $until) { Start-Sleep -Milliseconds 100 }
        Start-Sleep -Milliseconds 200
        $port = [System.IO.File]::ReadAllText((Join-Path $tmp "port.txt")).Trim()
        $bmp = Join-Path $tmp "shot.bmp"
        $envs = @{ NEM_HOME = (Join-Path $tmp "nemhome"); USERPROFILE = $tmp; LOCALAPPDATA = (Join-Path $tmp "local"); NEM_NO_SHELL_REGISTER = "1"
            NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1"; NEM_SNAPSHOT = $bmp; NEM_SHELL_THEME = $theme
            NEM_TEST_SCALE = "100"; NEM_TEST_AI_ENDPOINT = "http://127.0.0.1:$port" }
        $lock = Enter-NemLock
        $saved = @{}
        $p = $null
        try {
            foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
            $p = Start-Process -FilePath $Exe -WorkingDirectory $tmp -PassThru
            $null = $p.Handle
            if ($p.WaitForExit($Seconds * 1000)) { Write-Host "[shot] ${name}: 早く終わった（exit=$($p.ExitCode)）" }
        } finally {
            if ($p -and -not $p.HasExited) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }
            foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
            Exit-NemLock $lock
            if ($server -and -not $server.HasExited) { $server.Kill() }
        }
        if (Test-Path -LiteralPath $bmp) {
            $png = Join-Path $Out ($name + ".png")
            $img = [System.Drawing.Image]::FromFile($bmp)
            $img.Save($png, [System.Drawing.Imaging.ImageFormat]::Png)
            Write-Host ("[shot] {0} {1}x{2}" -f $png, $img.Width, $img.Height)
            $img.Dispose()
        } else { Write-Host "[shot] ${name}: 絵が無い" }
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
    }
}
