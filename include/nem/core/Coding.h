// NemCore: 文字コードと改行（files-state.md §3.1〜§3.3・§3.6）。
// 対応するのは UTF-8（BOM の有無）と CP932（Windows の表。W-14）、改行は LF と CRLF。
// バッファの中は常に Unicode（UTF-16）・改行は LF だけ。保存のときに戻す。
// Win32 の窓・描画には依存しない（MultiByteToWideChar／WideCharToMultiByte だけ使う）。
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nem::core {

enum class Encoding { Utf8, Cp932 };
enum class LineEnding { Lf, Crlf };

// coding の 3 つ組（encoding・lineEnding・bom）。bom は UTF-8 のときだけ意味を持つ。
struct FileCoding {
    Encoding encoding = Encoding::Utf8;
    LineEnding lineEnding = LineEnding::Lf;
    bool bom = false;

    static FileCoding defaults() { return FileCoding{}; }

    // describe-coding-system の coding の値: "utf-8"・"cp932"
    std::wstring codingName() const;
    // describe-coding-system の eol の値: "lf"・"crlf"
    std::wstring eolName() const;
    // describe-coding-system の name: <coding>[-with-signature]-<unix|dos>（例 utf-8-with-signature-unix）
    std::wstring name() const;
    // モードラインの印（推奨）: U:・U と円記号（バックスラッシュ）・S:・S と円記号（バックスラッシュ）
    std::wstring modelineMark() const;

    bool operator==(const FileCoding& o) const {
        return encoding == o.encoding && lineEnding == o.lineEnding && bom == o.bom;
    }
    bool operator!=(const FileCoding& o) const { return !(*this == o); }
};

// 読んだ結果。text は改行を LF に揃えた UTF-16。
struct DecodeResult {
    std::wstring text;
    FileCoding coding;
};

// CP932 は同じ字に符号が 2 つ以上ある字（NEC 13 区・NEC 選定 IBM 拡張）があり、Windows の表で符号化し直すとバイトが変わる。
// 読んだバイトと変わる行だけを覚えて、直していない行は保存で元のバイトのまま書く。
// 行の本文（改行なし）→ その本文の行の元のバイトを、ファイルに出た順に。
using Cp932Originals = std::map<std::wstring, std::vector<std::vector<unsigned char>>>;
// 符号化し直すと変わる行が無ければ空。lineEnding は読んだときの改行。
std::shared_ptr<const Cp932Originals> cp932Originals(const std::vector<unsigned char>& bytes, LineEnding lineEnding);
// encodeFileBytes と同じ。cp932 で originals があれば、本文が同じ行は元のバイトを使う。
std::vector<unsigned char> encodeFileBytesKeeping(const std::wstring& text, const FileCoding& coding, const Cp932Originals* originals);

// §3.2 読むときの判定の順。forced があればその 1 つだけを試す（cp932 を指定したときは BOM を見ない）。
// どちらでも読めなければ NemError「文字コードが読めません（utf-8・cp932 のどれでもない）」。
DecodeResult decodeFileBytes(const std::vector<unsigned char>& bytes, std::optional<Encoding> forced = std::nullopt);

// §3.3 保存。crlf なら LF を CR LF に、bom なら先頭に EF BB BF。
// cp932 で表せない文字があれば NemError「cp932 で表せない文字があります（<文字>）。M-x set-buffer-file-coding-system で utf-8 にしてください」。
std::vector<unsigned char> encodeFileBytes(const std::wstring& text, const FileCoding& coding);

// 厳密な UTF-8 のデコード（不正な列があれば nullopt）。BOM は呼ぶ側で除いておく。
std::optional<std::wstring> strictDecodeUtf8(const unsigned char* data, size_t size);
// 厳密な CP932 のデコード（Windows の表。読めないバイトがあれば nullopt）。
std::optional<std::wstring> strictDecodeCp932(const unsigned char* data, size_t size);

// CP932 への符号化。表せない文字があれば、その最初の文字（UTF-16 の 1 つか代用対の 2 つ）を badChar に入れて nullopt。
std::optional<std::vector<unsigned char>> encodeCp932(const std::wstring& text, std::wstring* badChar);

// §3.6 引数 `coding` の読み方。末尾 -unix／-dos → 改行、-with-signature → BOM、残りが文字コード。
// 大小を区別しない。別名 sjis・shift_jis・shift-jis・windows-31j は cp932。
// 誤りの文言は files-state.md §3.6 と一字一句同じ。
struct ParsedCodingName {
    Encoding encoding;
    bool bom;
    std::optional<LineEnding> lineEnding; // -unix／-dos が付いていたときだけ
};
ParsedCodingName parseCodingName(const std::wstring& value);

// §3.6 引数 `eol` の読み方: lf・crlf・unix・dos（大小を区別しない）。ほかは誤り。
LineEnding parseEolName(const std::wstring& value);

// 対話の補完の候補（§3.6）
std::vector<std::wstring> codingNameCandidates();

// 改行の判定: 最初の 3 つの改行がそろって CR LF なら crlf とし、すべての CR LF を LF にする。混在は lf（CR は文字のまま残る。S-39）。
LineEnding normalizeLineEndings(std::wstring& text);

} // namespace nem::core
