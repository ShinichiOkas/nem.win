// NemCore: 状態の置き場 `%USERPROFILE%\.nem`（files-state.md §1・W-23）。
// ここはパスとディレクトリの作成・利用者だけの ACL・原子的な書き込みの土台だけ。
// 各ファイル（custom.json・macros.json・compile-commands.json・history.json・llm.json）の中身の読み書きは担当の役が作る。
// JSON は UTF-8・BOM なし・正規形（Value::jsonString）で書く。読む側は空白・鍵の順に依存しない（Value::parseJson）。
#pragma once

#include "nem/Base.h"

#include <optional>
#include <string>
#include <vector>

namespace nem::core {


// ---- 置き場 ----

// `%USERPROFILE%\.nem`（環境変数 NEM_HOME があればそれ。検査が利用者の状態に触れないために使う）。
std::wstring nemDirectory();

// 撮影・検証の起動（環境変数 NEM_SNAPSHOT あり）か。真なら ~/.nem を読みも書きもしない（§1.1 推奨）。
bool isSnapshotLaunch();

// 各ファイルの絶対パス（nemDirectory() の下）
enum class StateFile { InitJs, CustomJson, MacrosJson, CompileCommandsJson, HistoryJson, LlmJson, Socket };
std::wstring stateFileName(StateFile f);   // 例 "custom.json"
std::wstring stateFilePath(StateFile f);   // 例 "C:\Users\me\.nem\custom.json"

// ---- ディレクトリ ----

// `~/.nem` が無ければ作る（利用者・SYSTEM・Administrators だけに完全な権限の ACL。0700 相当）。
// 既にあれば触らない。作れなければ NemError「<パス> に書けません: <理由>」。
void ensureNemDirectory();

// ---- 読み書き ----

// UTF-8 の文字列として読む（BOM があれば読み飛ばす W-20）。無ければ nullopt。読めなければ NemError。
std::optional<std::wstring> readStateText(StateFile f);

// JSON のオブジェクトとして読む。無い → nullopt。JSON でない・オブジェクトでない → 使わず nullopt を返し、
// unreadable に名前（例 "macros.json"）を足す（起動のまとめ「読めなかったもの: …」の材料。§1.3）。
std::optional<Value> readStateObject(StateFile f, std::vector<std::wstring>* unreadable = nullptr);

// UTF-8・BOM なしで原子的に書く（一時ファイル → 置き換え）。ディレクトリが無ければ作る。
// 書けなければ NemError「<ファイル名> に書けません: <理由>」（エコーに出して続けるのは呼ぶ側）。
void writeStateText(StateFile f, const std::wstring& text);

// JSON のオブジェクトを正規形で書く。
void writeStateObject(StateFile f, const Value& obj);

// 消す（history.json が空になったとき等）。無ければ何もしない。
void removeStateFile(StateFile f);

} // namespace nem::core
