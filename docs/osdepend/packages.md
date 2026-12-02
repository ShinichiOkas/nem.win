# packages.md の Windows 差分（nem.win）

共通仕様 `docs/spec/packages.md`（nem.mac の `docs/spec/`）に対する Windows 版の差分だけを書く。節の番号は共通仕様に合わせる。決定番号 W-36 の本体は `docs/decisions.md`、実装の経緯は `docs/spec-sync.md` の S-71〜S-76・S-91（旧 `spec-packages.md` §13 の実装メモは共通仕様へ移さず、この文書と追跡表に分けた。ソースの足がかりは `src/core/Packages.cpp`・`Startup.cpp`・`src/features/help/PackageCommands.cpp`）。

## 用語・置き場（§1・§2.1・§2.4）

- 状態の置き場は `%USERPROFILE%\.nem\`。user package の置き場は `%USERPROFILE%\.nem\scripts\`。設定項目 `user-scripts-directory` の既定値の文字列は `"~/.nem/scripts"`。
- 値に書ける形: 絶対のパス・`~` で始まるパス（`~` は `%USERPROFILE%`）・相対のパス（`%USERPROFILE%\.nem` からの相対）。区切りは `/` を書けて、`\` も受ける（W-10 と同じ扱い）。
- built-in package の置き場は、実行ファイルの隣の `nem-resources\scripts\`。リポジトリでは nem.win だけの物が `resources\scripts\`（`doctor.js`・`tetris.js`・`packages.js`）、nem.mac と共通の物は submodule の `Resources/modes/`（nem.mac が `Resources/scripts/` に改めたら追従する。S-79）。配布先の `nem-resources\scripts` へ `scripts/copy-builtin-scripts.ps1` が写す。nem.win は `nem-resources\modes\` を持たない。

## 起動の順（§2.2）

- 1（旧い状態の置き場からの引き継ぎ）は無い。

## `-q`（§5.2）

- 渡し方は `nem -q`・`nem --no-init-file`。nem.win は単一起動（動いている nem へ引き渡す）なので、**`-q` のときは引き渡さず、自分で起動する**。
- 検証用の起動（`nem --drive` など）は、環境変数 `NEM_HOME` で状態の置き場を差し替える。台本の実行器の `setup.home`（§12.1）はこの経路で偽の状態の置き場を渡す。

## 分離設計（§7）

- ① 実装本体の配り方: `build.ps1`（ビルドして置く）。
- ④ built-in package の配り方: `scripts/deploy.ps1 -ScriptsOnly`（ビルドを走らせず、`nem-resources\scripts` を更新して終わる。修正番号は上げない）。再ビルドは要らない。
- ⑤ user package は `%USERPROFILE%\.nem\scripts\` にコピーする。

## キー（§6.2）

- `describe-package` の `<f1> P` は `bindKey("<f1> P", "describe-package")`（`packages.js`）。
