# グループ 9: 静的な確かめ（インストーラ §5.1・状態の置き場の外の状態 §1.9・外部操作の口 §4.4・§1.1 の場所と撮影の起動・書けないとき §1.2）と、ファイルの表（§1.2）の行の総合
function Test-FsG9Static([hashtable]$Ctx) {
    $blob = Get-SourceBlob $Ctx
    $persist = Read-Utf8 (Join-Path $Ctx.Root "src\core\Persist.cpp")
    $bat = Read-Utf8 (Join-Path $Ctx.Root "install.bat"); $ips = Read-Utf8 (Join-Path $Ctx.Root "install.ps1"); $bld = Read-Utf8 (Join-Path $Ctx.Root "build.ps1")
    $inst = $bat + "`n" + $ips + "`n" + $bld
    $osd = Read-Utf8 (Join-Path $Ctx.Root "docs\osdepend\files-state.md")
    function Osd([string]$h) { $osd -match ("(?m)^##+ " + [regex]::Escape($h) + "[ ・.]") }
    # §1.1
    Ver "§1.1#1" "4f348eae" ($persist -match 'homeDirectory\(\)' -and $persist -match '\\\.nem' -and -not ($persist -match 'APPDATA|SHGetKnownFolderPath')) "状態の置き場がホームの直下の .nem でない"
    Ver "§1.1#3" "56d40da6" (($persist -match 'readStateText[\s\S]{0,120}isSnapshotLaunch\(\)') -and ($persist -match 'writeStateText[\s\S]{0,120}isSnapshotLaunch\(\)')) "NEM_SNAPSHOT の起動で読み書きしない条件が無い（静的）"
    # §1.2#2: 書けないとき（custom.json を読み取り専用にして save-options の書き出しを失敗させる）
    $d = New-FsHome $Ctx "writefail" { param($h) Write-F (Join-Path $h "custom.json") '{"tab-width":4}' }
    $cf = Join-Path (Join-Path $d "home") "custom.json"
    [System.IO.File]::SetAttributes($cf, [System.IO.FileAttributes]::ReadOnly)
    try { $r = Invoke-FsRun $Ctx $d "(function () { try { nem.call('set-option', {name: 'tab-width', value: 5}); nem.call('save-options'); return 'ok'; } catch (e) { return 'ERR ' + (e && e.message ? e.message : e); } })()" } finally { [System.IO.File]::SetAttributes($cf, [System.IO.FileAttributes]::Normal) }
    $wm = [string]$r.result
    $atomic = $blob -match "MoveFileExW|ReplaceFileW"
    $script:G9wf = @{ result = $wm; start = $r.start; text = $r.text }
    $hit = ($wm -match "^ERR custom\.json に書けません: ")
    Ver "§1.2#2" "0132aa1b" ($atomic -and $hit) "atomic=$atomic result=$wm"
    # §1.9
    $ev = @("ANTHROPIC_API_KEY", "OPENAI_API_KEY", "GEMINI_API_KEY", "GOOGLE_API_KEY", "XAI_API_KEY", "OLLAMA_HOST")
    $evOk = $true; foreach ($e in $ev) { if (-not $blob.Contains($e)) { $evOk = $false } }
    Ver "§1.9#1" "e1073c0c" ($persist -match "llm\.json" -and $blob -match "CredWrite" -and $blob -match "CredRead") "llm.json・資格情報の保管庫が無い"
    Ver "§1.9:row:API キー" "1660b331" ($blob -match "CredWriteW" -and $blob -match "CredReadW" -and $blob.Contains("app.nem.win.llm/")) "CredWriteW/CredReadW・対象名 app.nem.win.llm/ が無い"
    Ver "§1.9:row:API キー（環境変数の代わり）" "65a9a27c" $evOk "環境変数の名前がソースに無い"
    $llmKeys = ($blob.Contains("llm.provider") -and $blob.Contains("llm.model.") -and $blob.Contains("llm.ollama.host"))
    Ver "§1.9:row:LLM の選択（llm.provider・llm.model.<提供元>・llm.ollama.host）" "99061ea4" ($llmKeys -and $persist -match "LlmJson") "llm.json の鍵がソースに無い"
    Ver "§1.9:row:最初の窓の位置と大きさ" "de55ee92" ($blob -match "WINDOWPLACEMENT|GetWindowPlacement|SetWindowPlacement|RegSetValue|windowFrame") "窓の位置・大きさを覚える実装が見つからない"
    # §4.4
    $os = Read-Utf8 (Join-Path $Ctx.Root "src\features\os\ShellIntegration.cpp")
    Ver "§4.4#1" "20b545c5" (Osd "4.4") "osdepend に §4.4 が無い"
    Ver "§4.4#2" "e1977f1c" ($blob -match "nem\.sock" -and $blob -match "nemac") "nem.sock・nemac が無い"
    Ver "§4.4#3" "c5089431" ($os -match "OpenRequest|parseArguments|openRequests|nemac") "ShellIntegration が開く口（OpenRequest・nemac）を呼んでいない"
    # §5.1
    $steps = $bat -match "\[\d/%N%\]" -and $ips -match "\[\d/\d\]"
    $hasInstall = (Test-Path -LiteralPath (Join-Path $Ctx.Root "install.bat")) -and (Test-Path -LiteralPath (Join-Path $Ctx.Root "install.ps1"))
    # 稼働中の確認（致命）と自己検査は、ビルドを呼ぶ前にあり、失敗が Fail（exit 1）になること。実行ファイルは消してから置く（退けてから置く Move は無い）
    $iBuild = $ips.IndexOf('build.ps1")')
    $iRun = $ips.IndexOf('Get-Process -Name "nem"')
    $iSelf = $ips.IndexOf('scripts\selftest.ps1')
    # 本体（nem.exe）が走っていれば止めずに致命（Fail）・止めてよいのは置き先の補助プロセス（nem-mcp・nem-agent）だけ（$helpers を Stop-Process -Id が 1 か所。taskkill は無い）。
    $helperStop = ([regex]::Matches($ips, 'Stop-Process')).Count -eq 1 -and ($ips -match 'Stop-Process -Id \$helper\.Id') -and ($ips -notmatch 'taskkill') -and ($ips -match '\$proc\.ProcessName -eq "nem"') -and ($ips.IndexOf('Fail "nem is running') -lt $ips.IndexOf('Stop-Process'))
    $running = ($iRun -ge 0) -and ($iBuild -gt $iRun) -and ($ips -match 'Fail "nem is running') -and $helperStop
    $selftest = ($iSelf -ge 0) -and ($iBuild -gt $iSelf) -and ($ips -match 'Fail "selftest failed') -and (Test-Path -LiteralPath (Join-Path $Ctx.Root "scripts\selftest.ps1"))
    $moveAside = ($ips -match '\[System\.IO\.File\]::Delete\(\$dest\)') -and ($ips -notmatch '\[System\.IO\.File\]::Move\(\$dest')
    $mcpEx = $inst -match "claude mcp add nem"
    $warnPath = $ips -match "WARN: \`$InstallDir is not on PATH"
    $okLine = $bat -match "OK: " -and $ips -match "OK: nem installed"
    $fatal = ($bat -match "exit /b 1") -and ($ips -match "exit 1")
    $noMachine = -not ($inst -match "C:\\bin")
    $agentDir = $ips -match "AGENT_INSTALL_DIR" -and $ips -match "\.local\\bin"
    Ver "§5.1#1" "a1c85b84" $hasInstall "install.bat・install.ps1 が根に無い"
    Ver "§5.1#2" "498aa987" ($steps -and $fatal -and $noMachine) "満たすべき条件の総合"
    Ver "§5.1#3" "5a717ea1" $steps "手順の [n/N] が無い"
    Ver "§5.1#4" "bb4ac44c" (($bat -match ":fail_no_vs") -and ($bat -match ":fail_no_cmake") -and ($bat -match "exit /b 1")) "道具立てが無いとき致命にならない"
    Ver "§5.1#5" "186acfec" $running "稼働中の nem を検出して止めずに致命として終える処理が install.ps1 の最初（ビルドの前）に無い"
    Ver "§5.1#6" "fb088a1f" $selftest "自己検査（scripts\selftest.ps1）をビルドの前に通し、失敗なら致命にする手順が install.ps1 に無い"
    Ver "§5.1#7" "b15cacf1" $moveAside "実行ファイルを消してから置く処理（File.Delete）が無い・退けて置く Move が残っている"
    Ver "§5.1#8" "d90e6489" (Osd "2") "osdepend に §2（旧い名前の引き継ぎは不要）が無い"
    Ver "§5.1#9" "0107f0b8" ($okLine -and $mcpEx -and $warnPath) "OK 行=$okLine 登録の例（claude mcp add nem）=$mcpEx PATH の WARN=$warnPath"
    Ver "§5.1#10" "436807fb" $fatal "必須の手順の失敗で 0 以外にならない"
    Ver "§5.1#11" "6f7b5d0d" ($noMachine -and $agentDir) "マシン固有の置き先が既定にある・AGENT_INSTALL_DIR の決め方が無い"
    Ver "§5.1:row:nem 本体" "c870aa17" (($ips -match "nem\.exe") -and (Osd "5.2")) "install.ps1 が nem.exe を置かない・osdepend に §5.2（置き場の決め方）が無い"
    Ver "§5.1:row:nem（起動用のコマンド。§4.2。本体が兼ねるなら不要）" "bf520896" $agentDir "置き先の決め方（-InstallDir ＞ AGENT_INSTALL_DIR ＞ 既定 .local\bin）が install.ps1 に無い"
    Ver "§5.1:row:nem-mcp（標準入出力の MCP サーバー。AD-3）" "94818753" ($agentDir -and ($ips -match "nem-mcp\.exe")) "nem-mcp.exe の置き先の決め方が無い"
}

# 総合: §1.2 の表の行（ファイルの書き手・読む時期・形）を、ほかのグループの観測から確かめる
function Test-FsGZFinal([hashtable]$Ctx) {
    $byId = @{}; foreach ($r in $script:Recs) { $byId[$r.id] = $r }
    function A([string]$id, [string]$k) { if ($byId.ContainsKey($id)) { $byId[$id].attrs[$k] } else { $null } }
    function RuleOk([string]$id) { $byId.ContainsKey("rule:" + $id) -and ($byId["rule:" + $id].attrs.digest -notmatch "^不合格") }
    $jsonOk = { param($f) ((A "file:$f" "kind") -eq "json") -and ((A "file:$f" "bom") -eq "false") -and ((A "file:$f" "writers") -ne $null -or $f -eq "history.json") }
    Ver "§1.2:row:custom.json" "02d74e6b" ((& $jsonOk "custom.json") -and (A "load-step:3" "files") -eq "custom.json" -and (RuleOk "§1.4#2")) "custom.json の行"
    Ver "§1.2:row:macros.json" "af10ad4d" ((& $jsonOk "macros.json") -and (RuleOk "§1.5#2")) "macros.json の行"
    Ver "§1.2:row:compile-commands.json" "87e03d2f" ((& $jsonOk "compile-commands.json") -and (RuleOk "§1.6#2")) "compile-commands.json の行"
    Ver "§1.2:row:history.json" "75337f09" ((& $jsonOk "history.json") -and (RuleOk "§1.7#3")) "history.json の行"
    Ver "§1.2:row:init.js" "8e0d5278" (((A "file:init.js" "kind") -eq "js") -and (RuleOk "§1.3#6")) "init.js の行"
    Ver "§1.2:row:scripts/*.js" "ebcf57bf" (((A "file:scripts/*.js" "kind") -eq "js") -and (RuleOk "§1.3#5")) "scripts/*.js の行"
}
