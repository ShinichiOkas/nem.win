# regress の孤児（呼ばれない試験・検査の入口）の検査（scripts\lib\regress-orphans.ps1）の試験（#119）。regress.ps1 から呼ばれる。単独でも走る:
#   pwsh -File tests\regress-orphans\run.ps1
# 1. 今の作業ツリーに孤児が無いこと（tests・scripts の入口は、regress が呼ぶか、regress.ps1 先頭の EXCLUDE の表に理由つきで載っているか）
# 2. 検査自体の変異試験: 隔離した小さな根に孤児・理由のない表の行・古い表の行・コメントだけの言及・置き場に入らない台本・呼ばれない CMake の実行ファイル・名前の部分一致を作り、
#    それぞれが失敗になること（と、直せば通ること）。
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
. (Join-Path $root "scripts\lib\regress-orphans.ps1")
$fail = 0
function Check([string]$Name, [bool]$Ok, [string]$Detail = "") { if ($Ok) { Write-Host "PASS $Name" } else { $script:fail++; Write-Host "FAIL $Name $Detail" } }

# ---- 1. 今の木
$real = @(Get-RegressOrphanProblems -Root $root)
Check "今の作業ツリーに孤児が無い" ($real.Count -eq 0) ($real -join " / ")

# ---- 2. 変異試験
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-orphans-" + $PID)
$utf8 = New-Object System.Text.UTF8Encoding($false)
function New-Tree([string]$Name, [hashtable]$Files) {
    $r = Join-Path $tmp $Name
    foreach ($k in $Files.Keys) {
        $p = Join-Path $r $k
        New-Item -ItemType Directory -Force -Path (Split-Path $p -Parent) | Out-Null
        [System.IO.File]::WriteAllText($p, $Files[$k], $utf8)
    }
    $r
}
$baseRegress = "# 先頭`nInvoke-Stage `"a`" { & `$ps -File (Join-Path `$root `"tests\a\run.ps1`") }`n"
try {
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $base = @{ "scripts/regress.ps1" = $baseRegress; "tests/a/run.ps1" = "Write-Host ok`n" }
    function Mutate([hashtable]$Extra) { $h = @{} + $base; foreach ($k in $Extra.Keys) { $h[$k] = $Extra[$k] }; $h }
    function Run([string]$Name, [hashtable]$Files) { @(Get-RegressOrphanProblems -Root (New-Tree $Name $Files)) }

    $p = Run "clean" $base
    Check "変異: 孤児の無い小さな根は通る" ($p.Count -eq 0) ($p -join " / ")

    $p = Run "orphan" (Mutate @{ "tests/b/orphan-test.ps1" = "x`n" })
    Check "変異: 呼ばれない入口は孤児（失敗）" (@($p | Where-Object { $_ -match "孤児.*tests/b/orphan-test.ps1" }).Count -eq 1) ($p -join " / ")

    $p = Run "excluded" (Mutate @{ "tests/b/orphan-test.ps1" = "x`n"; "scripts/regress.ps1" = $baseRegress + "# EXCLUDE: tests/b/orphan-test.ps1 | 手動の道具で合否を出さない測定のため`n" })
    Check "変異: 表に理由つきで載せれば通る" ($p.Count -eq 0) ($p -join " / ")

    $p = Run "noreason" (Mutate @{ "tests/b/orphan-test.ps1" = "x`n"; "scripts/regress.ps1" = $baseRegress + "# EXCLUDE: tests/b/orphan-test.ps1 | 短い`n" })
    Check "変異: 理由が短い・無い表の行は失敗" (@($p | Where-Object { $_ -match "理由が無い" }).Count -ge 1) ($p -join " / ")

    $p = Run "badformat" (Mutate @{ "scripts/regress.ps1" = $baseRegress + "# EXCLUDE: tests/b/orphan-test.ps1 理由の区切りが無い`n" })
    Check "変異: 書式の違う表の行は失敗" (@($p | Where-Object { $_ -match "書式が違う" }).Count -ge 1) ($p -join " / ")

    $p = Run "stale" (Mutate @{ "scripts/regress.ps1" = $baseRegress + "# EXCLUDE: tests/zzz/gone.ps1 | もう無いファイルの行を残した古い行`n" })
    Check "変異: 何にも当たらない表の行（古い行）は失敗" (@($p | Where-Object { $_ -match "何にも当たらない" }).Count -ge 1) ($p -join " / ")

    $p = Run "stale2" (Mutate @{ "scripts/regress.ps1" = $baseRegress + "# EXCLUDE: tests/a/run.ps1 | 呼ばれているのに表にも載せた古い行`n" })
    Check "変異: regress が直接呼んでいる物が表にあれば失敗（古い行）" (@($p | Where-Object { $_ -match "直接呼んでいる" }).Count -ge 1) ($p -join " / ")

    $p = Run "comment" (Mutate @{ "tests/c/run.ps1" = "x`n"; "scripts/regress.ps1" = $baseRegress + "# tests\c\run.ps1 はコメントに書いただけ`n" })
    Check "変異: コメントに書いただけでは呼んだことにならない" (@($p | Where-Object { $_ -match "孤児.*tests/c/run.ps1" }).Count -eq 1) ($p -join " / ")

    $p = Run "substr" (Mutate @{ "scripts/state-test.ps1" = "x`n"; "scripts/files-state-test.ps1" = "x`n"; "scripts/regress.ps1" = $baseRegress + "Invoke-Stage `"f`" { & `$ps -File (Join-Path `$PSScriptRoot `"files-state-test.ps1`") }`n" })
    Check "変異: 名前の一部の一致（files-state-test.ps1 で state-test.ps1）は呼んだことにならない" (@($p | Where-Object { $_ -match "孤児.*scripts/state-test.ps1" }).Count -eq 1 -and @($p | Where-Object { $_ -match "files-state-test" }).Count -eq 0) ($p -join " / ")

    $p = Run "json" (Mutate @{ "tests/d/30-x.json" = '{"name":"x","steps":[]}' })
    Check "変異: 実行器の置き場に出ない台本は失敗" (@($p | Where-Object { $_ -match "台本の置き場" }).Count -eq 1) ($p -join " / ")
    $p = Run "json-ok" (Mutate @{ "tests/d/30-x.json" = '{"name":"x","steps":[]}'; "scripts/regress.ps1" = $baseRegress + "foreach (`$d in `"d`") { Invoke-Stage `"c`" { & `$ps -File conformance.ps1 -ScriptDir tests\`$d } }`n" })
    Check "変異: 置き場の名前が regress に出れば通る" ($p.Count -eq 0) ($p -join " / ")
    $p = Run "json-nosteps" (Mutate @{ "tests/d/replies.json" = '{"a":1}' })
    Check "変異: steps を持たない json は台本でない（失敗にしない）" ($p.Count -eq 0) ($p -join " / ")

    $p = Run "cmake" (Mutate @{ "CMakeLists.txt" = "add_executable(nem-unit-test EXCLUDE_FROM_ALL tests/u/main.cpp)`n" })
    Check "変異: 呼ばれない EXCLUDE_FROM_ALL の実行ファイルは失敗" (@($p | Where-Object { $_ -match "nem-unit-test" }).Count -eq 1) ($p -join " / ")
    $p = Run "cmake-ok" (Mutate @{ "CMakeLists.txt" = "add_executable(nem-unit-test EXCLUDE_FROM_ALL tests/u/main.cpp)`n"; "scripts/regress.ps1" = $baseRegress + "Invoke-Stage `"u`" { build.ps1 -Target nem-unit-test }`n" })
    Check "変異: regress が名前を出せば通る" ($p.Count -eq 0) ($p -join " / ")

    $p = Run "cmake-called" (Mutate @{ "CMakeLists.txt" = "add_custom_command(COMMAND powershell -File scripts/tool.ps1)`n"; "scripts/tool.ps1" = "x`n" })
    Check "変異: CMake が呼ぶ道具は呼ばれている" ($p.Count -eq 0) ($p -join " / ")
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
if ($fail) { Write-Host "FAIL regress-orphans: $fail 件"; exit 1 }
Write-Host "regress-orphans: すべて通った"
exit 0
