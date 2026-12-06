// nem の操作一覧（<f1> t・M-x help-with-tutorial）。GNU Emacs Survival Card v31 と同じ粒度で、nem 独自の操作も載せる。
// AD-5: 一覧の中身（区分・コマンド・説明）は宣言なので JS。キーはコアが実際の割り当てから引く（割り当てを変えても一覧がずれない）。
// 本格的なチュートリアルは機能が落ち着いてから（師匠 2026-11-29）。
(function () {
  nem.setSurvivalCard({
    title: "nem Survival Card — 基本の操作（GNU Emacs Survival Card と同じ粒度。nem 独自の操作も）",
    intro: "C-x は Ctrl を押しながら x、M-x は " + (nem.platform === "win" ? "Alt" : "Option") + " を押しながら x（または ESC の後に x）。本格的なチュートリアルは後で。",
    // キーが複数あるコマンドで先に見せるキー（実際に割り当てがあるものだけ出る）
    preferredKeys: {
      "set-mark-command": ["C-SPC"],
      "undo": ["C-x u", "C-/"],
      "goto-line": ["M-g M-g"],
      "minibuffer-complete": ["TAB"],
      "previous-history-element": ["M-p", "<up>"],
      "next-error": ["C-x `"],
    },
    sections: [
      {title: "起動と終了・ファイル", items: [
        ["save-buffers-kill-terminal", "終了する"],
        ["find-file", "ファイルを開く（ディレクトリなら Dired）"],
        ["save-buffer", "保存する"],
        ["write-file", "名前を付けて保存する"],
        ["kill-buffer", "バッファを閉じる"],
        ["keyboard-quit", "やめる（ミニバッファ・検索・前置き・マクロの記録）"],
        ["undo", "取り消す"],
        ["revert-buffer", "ファイルから読み直す"],
        ["cd", "カレントディレクトリを変える"],
      ]},
      {title: "移動", items: [
        ["recenter-top-bottom", "今の行を窓の中央へ"],
        ["switch-to-buffer", "バッファを切り替える"],
        ["beginning-of-buffer", "バッファの先頭へ"],
        ["end-of-buffer", "バッファの末尾へ"],
        ["goto-line", "行番号へ飛ぶ"],
      ]},
      {title: "窓", items: [
        ["delete-window", "今の窓を閉じる"],
        ["delete-other-windows", "今の窓だけにする"],
        ["split-window-below", "上下に分ける"],
        ["split-window-right", "左右に分ける"],
        ["other-window", "次の窓へ"],
      ]},
      {title: "領域・切り取りと貼り付け", items: [
        ["set-mark-command", "マークを置く（領域の始まり）"],
        ["mark-paragraph", "段落を選ぶ"],
        ["mark-whole-buffer", "全体を選ぶ"],
        ["kill-region", "領域を切り取る"],
        ["kill-ring-save", "領域を写す"],
        ["kill-line", "行末まで切り取る"],
        ["backward-kill-word", "前の語を切り取る"],
        ["yank", "貼る（他のアプリのコピーも）"],
        ["yank-pop", "貼ったものを一つ前の切り取りに替える"],
      ]},
      {title: "検索・置換（正規表現は ICU の書き方、置換は $1）", items: [
        ["isearch-forward", "前へ探す（もう一度押すと次へ）"],
        ["isearch-backward", "後ろへ探す"],
        ["isearch-forward-regexp", "正規表現で前へ探す"],
        ["isearch-backward-regexp", "正規表現で後ろへ探す"],
        ["query-replace", "確かめながら置き換える（SPC 置換・DEL 飛ばす・! 全部・^ 戻る・RET 終わる）"],
        ["query-replace-regexp", "正規表現で確かめながら置き換える"],
      ]},
      {title: "補完と履歴（ミニバッファ）", items: [
        ["minibuffer-complete", "コマンド名・ファイル名・バッファ名を補完（M-x では SPC で語ごと、? で一覧）"],
        ["previous-history-element", "前に入力したもの（M-n で戻る）"],
        ["dabbrev-expand", "前に出てきた語で補う（続けて押すと次）"],
      ]},
      {title: "編集", items: [
        ["indent-for-tab-command", "モードの規則で字下げ（RET・} でも）"],
        ["fill-paragraph", "段落を詰め直す（fill-column）"],
        ["copy-to-register", "領域をレジスタへ"],
        ["insert-register", "レジスタから入れる"],
        ["point-to-register", "位置をレジスタへ"],
        ["jump-to-register", "レジスタの位置へ飛ぶ"],
      ]},
      {title: "キーボードマクロ（コマンドと引数の列で記録・AI のツールと同じ形）", items: [
        ["start-kbd-macro", "記録を始める（C-u で足す）"],
        ["end-kbd-macro", "記録を終える"],
        ["call-last-kbd-macro", "流す（続けて e で繰り返し、C-u 0 で誤りまで）"],
        ["describe-kbd-macro", "中身を見る"],
        ["name-last-kbd-macro", "名前を付けてコマンドにする"],
      ]},
      {title: "シェルと端末（nem 独自: 端末の中で Coding agent が動く）", items: [
        ["shell-command", "シェルのコマンド（C-u で挿入、末尾 & で裏で）"],
        ["shell-command-on-region", "領域をコマンドに通す（C-u で置き換え）"],
        ["terminal", "バッファの中に端末（claude なども動く）"],
        ["terminal-copy-mode", "端末でエディタ操作に（移動・検索・コピー）"],
        ["terminal-char-mode", "端末へ戻る"],
        ["terminal-interrupt", "端末へ C-c を送る"],
      ]},
      {title: "ビルド（今風: プロジェクトの種類から既定のコマンド）", items: [
        ["compile", "ビルドする（swift build・cargo build・npm run build など）"],
        ["next-error", "次のエラーの場所へ"],
        ["previous-error", "前のエラーの場所へ"],
        ["recompile", "*compilation* で g: もう一度"],
      ]},
      {title: "Dired（d 印・u 外す・x 消す〈ゴミ箱へ〉・C 写す・RET 開く・^ 上へ・s 並べ替え・g 読み直し）", items: [
        ["dired", "ディレクトリの一覧を開く"],
      ]},
      {title: "文字コード（UTF-8・CP932、改行 LF・CRLF。モードラインの U: S\\）", items: [
        ["set-buffer-file-coding-system", "保存の文字コード・改行を変える（例: cp932-dos）"],
        ["revert-buffer-with-coding-system", "文字コードを指定して読み直す"],
      ]},
      {title: "設定とモード", items: [
        ["customize", "設定画面（⌘, も）。RET 変える・C-c C-c 保存"],
        ["set-option", "設定項目を一つ変える（C-u でこのバッファだけ）"],
        ["describe-mode", "今のモードの説明"],
        ["eval-expression", "JavaScript を評価する（user package は ~/.nem/init.js）"],
      ]},
      {title: "AI（nem 独自）", items: [
        ["llm", "領域を LLM に渡して応答で置き換える"],
        ["llm-select-provider", "LLM を選ぶ（Ollama・Anthropic・OpenAI・Gemini・Grok）"],
        ["siri", "領域を端末内の Apple Intelligence に渡す"],
      ]},
      {title: "ヘルプ（C-h は DEL のまま。<f1> がヘルプの前置き）", items: [
        ["help-for-help", "ヘルプの一覧"],
        ["describe-key", "キーの説明"],
        ["describe-command", "コマンドの説明"],
        ["apropos-command", "名前・説明でコマンドを探す"],
        ["describe-bindings", "今効くキーの一覧"],
        ["help-with-tutorial", "この一覧"],
      ]},
    ],
  });
})();
