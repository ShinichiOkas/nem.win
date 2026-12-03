# 木を消す共通の部品（dot-source して使う）。Remove-Item -Recurse を、junction・ディレクトリのシンボリックリンクが残ったまま撃たない。
# Windows PowerShell 5.1 の Remove-Item -Recurse は junction をたどって「リンク先の中身」まで消す（作業ツリーの external\webview2-sdk を
# junction で本体へつないだ木を消して、本体の中身が空になった事故の再発防止）。ここでは先に、木の中のリンクを「リンクだけ」外す
# （cmd /c rmdir。リンク先は消えない）。外せなかったリンクが残るなら、消さずに偽を返す。
#   . (Join-Path $PSScriptRoot "lib\remove-nem-tree.ps1")      # 呼ぶ側の位置に合わせた相対パス
#   Remove-NemTree $dir                              # 消えなくても例外にしない（偽を返す）。1 回だけ試す
#   Remove-NemTree $dir -Retry 20 -DelayMs 500       # 子プロセスが握っていることがある所（WebView2 の一時フォルダなど）は再試行する
#   Remove-NemTree $dir -Throw                       # 消えなければ例外（ErrorAction Stop だった所）
# 戻り値: 消えた（初めから無かった）なら真。
function Test-NemReparsePoint([string]$Path) {
    try { return ([System.IO.File]::GetAttributes($Path) -band [System.IO.FileAttributes]::ReparsePoint) -ne 0 } catch { return $false }
}

# $Path の下（と $Path 自身）にあるリンクを外す。外せずに残ったリンクの数を返す
function Remove-NemLinksInTree([string]$Path) {
    $left = 0
    if (Test-NemReparsePoint $Path) {
        $null = & cmd.exe /c rmdir ('"' + $Path + '"') 2>&1
        if (Test-NemReparsePoint $Path) { return 1 }
        return 0
    }
    $stack = New-Object System.Collections.Generic.Stack[string]
    $stack.Push($Path)
    while ($stack.Count -gt 0) {
        $d = $stack.Pop()
        $subs = @()
        try { $subs = @([System.IO.Directory]::EnumerateDirectories($d)) } catch { continue }   # 読めない所は Remove-Item の側で扱う
        foreach ($e in $subs) {
            if (Test-NemReparsePoint $e) {
                $null = & cmd.exe /c rmdir ('"' + $e + '"') 2>&1   # リンクだけを外す（リンク先は触れない）
                if (Test-NemReparsePoint $e) { $left++ }
            } else {
                $stack.Push($e)
            }
        }
    }
    return $left
}

function Remove-NemTree {
    param(
        [Parameter(Mandatory = $true, Position = 0)][string]$Path,
        [int]$Retry = 1,
        [int]$DelayMs = 300,
        [switch]$Throw
    )
    $Path = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Path)   # 相対パスは PowerShell の今の場所から（.NET の側の既定の場所とずれない）
    $exists = { [System.IO.Directory]::Exists($Path) -or [System.IO.File]::Exists($Path) }
    $last = $null
    for ($i = 0; $i -lt [Math]::Max(1, $Retry); $i++) {
        if (-not (& $exists)) { return $true }
        if ([System.IO.Directory]::Exists($Path)) {
            $left = Remove-NemLinksInTree $Path
            if ($left -gt 0) {
                $last = "リンク（junction・シンボリックリンク）が $left 個外せない。リンク先を消さないよう、木ごと消さずに止めた: $Path"
                break
            }
        }
        if (-not (& $exists)) { return $true }   # 木そのものがリンクだった（外した）
        try { Remove-Item -LiteralPath $Path -Recurse -Force -ErrorAction Stop } catch { $last = $_.Exception.Message }
        if (-not (& $exists)) { return $true }
        if ($i + 1 -lt $Retry) { Start-Sleep -Milliseconds $DelayMs }
    }
    if ($Throw) { throw ("Remove-NemTree: 消せない: " + $Path + " " + $last) }
    return $false
}
