# nem.mac への提案: ユーザーの JS の置き場・パッケージ・機能の版（骨子）

状態: **骨子（書きかけ）。実装なし。nem.win・nem.mac とも未実装。** 課題は [#51](https://github.com/ShinichiOkas/nem.win/issues/51)。詳細は追って詰める。

## 決めたこと（利用者の指示 2026-12-02）

1. 置き場は `~/.nem/scripts/`（Windows は `%USERPROFILE%\.nem\scripts\`）。変数名 `user-scripts-directory`。
2. 用語は GNU Emacs に揃える: library（読まれる JS ファイル）・package（版・依存のヘッダを持つ配る単位。v1 は 1 ファイル = 1 パッケージ）・built-in package（同梱）・user package（`user-scripts-directory`）・feature（API のまとまり）。`extension`・`user-mode`・`modes` は使わない。
3. ヘッダは Emacs の規約に倣う（`// <name> --- <説明>`・`Version:`・`Package-Requires:`・`Keywords:`・`URL:`）。
4. 必要な機能は版つきで宣言する（`nem` = 共通仕様の版、機能名 = 機能ごとの版）。満たさなければ読まず、`list-packages` に理由を出す。
5. 起動の順: 既定値 → `custom.json` → built-in package → user package → `init.js` → コマンドラインのファイル。
6. 無効化は Emacs の `-q`（`--no-init-file`）に揃える。一部だけは `package-load-list`。
7. 分離設計（実行ファイル・共通仕様・機能・built-in・user package・設定の版と更新の方法を分ける）を独立の節にする。
8. パッケージ管理（`package-install` など）は v1 の範囲外。用語・名前だけ将来のために予約する。
9. 安全: user package は `init.js` と同じ信頼の水準。

（以降の節は追って書く）
