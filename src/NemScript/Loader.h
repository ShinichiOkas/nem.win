// NemScript: 起動時の JS の読み込み（js-api.md §5・W-9・W-21）。
//   順: 同梱の JS（modes の *.js）をファイル名の順（バイト順）→ %USERPROFILE%\.nem\init.js。
//   同梱の JS は submodule（external\nem.mac\Resources\modes）のファイルをそのまま読む（W-9。手で写さない・書き換えない）。
//   導入した nem は、build.ps1 が submodule から exe の隣の nem-resources\modes へ置いた物を読む。
//   読めないファイル（無い・UTF-8 でない）は黙って飛ばす。JS の誤りはファイルごとに貯めて、init.js の後に 1 つの文言にまとめる:
//     「JS の読み込みで誤り: <ファイル名>: <文言> / <ファイル名>: <文言> / …」
//   init.js の誤りも同じ文言に入る。起動とこの読み込みでは JS のタイマーを消さない（load-file だけが消す）。
//   NemCore はこのヘッダに依存しない（NemScript → NemCore の向きだけ）。
#pragma once

#include "NemScript/ScriptHost.h"

#include <optional>
#include <string>
#include <vector>

namespace nem {

class Loader {
public:
    struct FileResult {
        std::wstring path;      // 読んだファイルの絶対パス
        std::wstring name;      // 表示用（ファイル名だけ。init.js は "init.js"）
        bool read = false;      // 読めた（無い・UTF-8 でないは false。飛ばす）
        std::wstring error;     // JS の誤り（空なら成功）。「JS error（N 行目）: …」の形
    };
    struct Result {
        std::vector<FileResult> files;   // 読んだ順
        std::wstring summary;            // 誤りが 1 つでもあれば「JS の読み込みで誤り: …」。無ければ空
        size_t errorCount() const;
    };

    explicit Loader(ScriptHost& host) : host_(host) {}

    // 同梱の JS を dir から名前の順に読み、次に initPath を読む。dir が空・無ければ同梱は飛ばす。initPath が空・無ければ飛ばす。
    Result loadAll(const std::wstring& bundledDir, const std::wstring& initPath);

    // 1 つのファイルを読んで評価する。読めなければ read=false。JS の誤りは error に入れる（投げない）。
    FileResult loadFile(const std::wstring& path, const std::wstring& displayName);

    // 同梱の JS の置き場（最初に見つかった物。無ければ空）:
    //   ① <exeDir>\nem-resources\modes  ② 環境変数 NEM_RESOURCES（<値>\modes）  ③ 開発時: <exeDir> の上を辿って external\nem.mac\Resources\modes
    static std::wstring bundledModesDirectory(const std::wstring& exeDir);
    // %USERPROFILE%\.nem\init.js（NEM_HOME があればその下。NEM_SNAPSHOT か置き場が無ければ空）。ファイルの有無は見ない。
    static std::wstring initJsPath();
    // dir の *.js をファイル名のバイト順（wcscmp）で並べて絶対パスで返す。
    static std::vector<std::wstring> listJsFiles(const std::wstring& dir);

private:
    ScriptHost& host_;
};

} // namespace nem
