# 仕様の委任の対応表（機械が持つ。docs\osdepend の宣言の自己申告を信じず、「この ID は仕様のこの行の範囲に入る」を機械で照合するための表）。
# scripts\iface-diff.ps1 が $Root の scripts\iface\_delegation-rules.ps1 として読む（試験は写しに試験用の規則を足す）。
#   id        宣言の ID の正規表現（完全一致。前方一致・ワイルドカードの `*` は宣言に書けない＝今ある名前を 1 件ずつ宣言する。列挙に無い名前が出たら宣言なしの差で赤）
#   chapter   根拠の章（docs\spec\<chapter>.md）
#   section   根拠の節番号
#   part      空でなければ、その節の表の第 1 列（部品名）。根拠は 「部品」「第 2 列の原文の一部」 の 2 つの引用で書き、第 2 列に snippet が入っていること。表の見出し行は引けない
#   snippet   引いた行（part が空なら、引いた原文）に入っていなければならない語。ID の範囲を行の言葉で縛る
# 新しい委任の宣言を足すときは、この表にも規則を足す（足さなければ「対応表に無い」で赤）。
$script:DelegationRules = @(
    @{ id = '^win:cli\.extra\.flag/(--drive|--conformance|--dump-registry)$'; chapter = 'platform'; section = '1'; part = '自己検査'; snippet = '検査と撮影の道具' }
    @{ id = '^win:cli\.extra\.flag/--unregister-shell$'; chapter = 'platform'; section = '1'; part = 'OS 連携'; snippet = 'OS の連携機能' }
    @{ id = '^win:cli\.extra\.env/NEM_[A-Z0-9]+(_[A-Z0-9]+)*$'; chapter = 'platform'; section = '1'; part = '自己検査'; snippet = '検査と撮影の道具' }
    @{ id = '^win:cli\.extra\.install\.param/-(BuildDir|NoBuild|SelfTest)$'; chapter = 'platform'; section = '1'; part = 'インストール'; snippet = '導入の手順' }
    @{ id = '^win:cli\.extra\.install\.param/-(NoShortcut|StartMenuDir|Unregister)$'; chapter = 'platform'; section = '1'; part = 'OS 連携'; snippet = 'OS の連携機能' }
    @{ id = '^win:terminal\.attr\.msg:\[Process killed by signal <番号>( \(core dumped\))?\]\.inImpl$'; chapter = 'terminal'; section = '2.7'; part = ''; snippet = 'シグナルの仕組みが無い OS では、この行は出ない' }
)
