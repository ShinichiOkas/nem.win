# 共通仕様（external\nem.mac の docs\spec\*.md ほか）が OS ニュートラルかを確かめる。
# 検査の本体は nem.mac の scripts/spec-neutral-check.py（OS 名・OS の API・OS 流の表記・実装のソース参照を検出）。
# OS の差分は各リポジトリの docs\osdepend\ に書く（ここは検査しない）。
#   powershell -File scripts\spec-neutral-check.ps1
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
$spec = Join-Path $repo "external\nem.mac"
$env:PYTHONIOENCODING = "utf-8"
& python -I (Join-Path $spec "scripts\spec-neutral-check.py") $spec
exit $LASTEXITCODE
