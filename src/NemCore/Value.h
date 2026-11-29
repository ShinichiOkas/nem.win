// NemCore: 引数・戻り値の値（commands.md §3）。JSON と同じ形: null・bool・int・string・list・object。
// 数は整数だけ。JSON の読み書きは正規形（鍵の順・空白なし・`/` と非 ASCII はエスケープしない）。
#pragma once

#include <exception>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nem {

// UTF-8 <-> UTF-16（Windows の文字列は UTF-16。ファイルと標準出力は UTF-8）。
std::wstring utf8ToWide(const std::string& s);
std::string wideToUtf8(const std::wstring& s);

// nem の誤り。文言は仕様（commands.md・concepts.md）の台本と一字一句同じにする。
struct NemError : std::exception {
    std::wstring message;
    std::string utf8;
    explicit NemError(std::wstring m) : message(std::move(m)), utf8(wideToUtf8(message)) {}
    const char* what() const noexcept override { return utf8.c_str(); }
};

struct Value {
    enum class Kind { Null, Bool, Int, String, List, Object };

    Kind kind = Kind::Null;
    bool b = false;
    long long i = 0;
    std::wstring s;
    std::vector<Value> list;
    std::map<std::wstring, Value> object; // std::map なので鍵の順に並ぶ（正規形）

    Value() = default;
    static Value null() { return Value(); }
    static Value boolean(bool v) { Value x; x.kind = Kind::Bool; x.b = v; return x; }
    static Value integer(long long v) { Value x; x.kind = Kind::Int; x.i = v; return x; }
    static Value string(std::wstring v) { Value x; x.kind = Kind::String; x.s = std::move(v); return x; }
    static Value array(std::vector<Value> v = {}) { Value x; x.kind = Kind::List; x.list = std::move(v); return x; }
    static Value obj(std::map<std::wstring, Value> v = {}) { Value x; x.kind = Kind::Object; x.object = std::move(v); return x; }

    bool isNull() const { return kind == Kind::Null; }
    bool isBool() const { return kind == Kind::Bool; }
    bool isInt() const { return kind == Kind::Int; }
    bool isString() const { return kind == Kind::String; }
    bool isList() const { return kind == Kind::List; }
    bool isObject() const { return kind == Kind::Object; }

    // 型名（commands.md §3.1）: boolean・integer・string・array・object。null は "null"。
    std::wstring typeName() const;

    // 型名（integer・string・boolean・array・object・any、または `|` でつないだもの・null）に合うか。
    bool matchesType(const std::wstring& type) const;

    // object の鍵を引く。無ければ nullptr。object でなければ nullptr。
    const Value* get(const std::wstring& key) const;
    Value& set(const std::wstring& key, Value v) { kind = Kind::Object; return object[key] = std::move(v); }

    // 正規形の JSON（commands.md §3.3）。
    std::wstring jsonString() const;

    // 文字列にしたとき（§3.1 description）: null は nil、真偽は t／nil、文字列は中身のまま、ほかは JSON。
    std::wstring description() const;

    // JSON の値として比べる（鍵の順・空白は問わない）。
    bool operator==(const Value& o) const;
    bool operator!=(const Value& o) const { return !(*this == o); }

    // JSON を読む。整数でない数（1.5・NaN）・読めない文は NemError。
    static Value parseJson(const std::wstring& text);
};

// 引数の宣言（commands.md §2）。`def` が無ければ必須。null を既定にすると「省略可・省略時は値なし」。
struct Param {
    std::wstring name;
    std::wstring type; // integer | string | boolean | array | object | any
    std::wstring doc;
    std::optional<Value> def;

    bool required() const { return !def.has_value(); }

    // よく使う宣言
    static Param count(long long dflt = 1, std::wstring doc = L"繰り返し回数。負なら逆向き（C-u の前置引数）") {
        return Param{L"count", L"integer", std::move(doc), Value::integer(dflt)};
    }
    static Param requiredInt(std::wstring name, std::wstring doc) { return Param{std::move(name), L"integer", std::move(doc), std::nullopt}; }
    static Param requiredString(std::wstring name, std::wstring doc) { return Param{std::move(name), L"string", std::move(doc), std::nullopt}; }
    static Param optional(std::wstring name, std::wstring type, std::wstring doc, Value dflt = Value::null()) {
        return Param{std::move(name), std::move(type), std::move(doc), std::move(dflt)};
    }
};

// 呼び出し `{name, args}`（マクロ・ツールコールと同じ形）。
struct Invocation {
    std::wstring name;
    Value args = Value::obj();

    Value toValue() const;
};

} // namespace nem
