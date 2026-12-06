// 標準出力・標準エラーへ出す（cli.md §4〜§6・§10）。窓のアプリ（GUI サブシステムの nem.exe）でも、呼び出した端末へ出る。
// 端末（コンソール）へは WriteConsoleW（コードページに依らず正しく表示）、リダイレクト・パイプへは UTF-8 のバイト列（BOM なし）をそのまま書く。
#pragma once
#include <string>

namespace nem::os {

enum class StdStream { Out, Err };

// text は UTF-16。改行は呼ぶ側が LF で渡す。出力先が無ければ（エクスプローラーからの起動など）何もしない
void writeStd(StdStream stream, const std::wstring& text);

}  // namespace nem::os
