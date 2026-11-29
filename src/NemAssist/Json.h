// NemAssist: HTTP の本体で使う小さな JSON 値（UTF-8）。
// 中核の Value（NemCore/Value.h）が main に揃うまでの仮の部品。提供元との往復（要求の組み立て・応答の読み）だけに使う。
// 鍵は std::map なので正規形（鍵の順）で並ぶ。数は整数と小数を区別して持つ（応答に小数が来ることがある）。
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace nem::assist {

struct Json {
    enum class Kind { Null, Bool, Int, Double, String, Array, Object };

    Kind kind = Kind::Null;
    bool b = false;
    long long i = 0;
    double d = 0.0;
    std::string s;
    std::vector<Json> array;
    std::map<std::string, Json> object;

    Json() = default;
    static Json null() { return Json(); }
    static Json boolean(bool v) { Json x; x.kind = Kind::Bool; x.b = v; return x; }
    static Json integer(long long v) { Json x; x.kind = Kind::Int; x.i = v; return x; }
    static Json number(double v) { Json x; x.kind = Kind::Double; x.d = v; return x; }
    static Json string(std::string v) { Json x; x.kind = Kind::String; x.s = std::move(v); return x; }
    static Json arr(std::vector<Json> v = {}) { Json x; x.kind = Kind::Array; x.array = std::move(v); return x; }
    static Json obj(std::map<std::string, Json> v = {}) { Json x; x.kind = Kind::Object; x.object = std::move(v); return x; }

    bool isNull() const { return kind == Kind::Null; }
    bool isBool() const { return kind == Kind::Bool; }
    bool isInt() const { return kind == Kind::Int; }
    bool isDouble() const { return kind == Kind::Double; }
    bool isNumber() const { return isInt() || isDouble(); }
    bool isString() const { return kind == Kind::String; }
    bool isArray() const { return kind == Kind::Array; }
    bool isObject() const { return kind == Kind::Object; }

    // object の鍵を引く。無い・object でないなら nullptr。
    const Json* get(std::string_view key) const;
    Json& set(std::string key, Json v) { kind = Kind::Object; return object[std::move(key)] = std::move(v); }

    // 便利: 鍵の文字列（無ければ空）。
    std::string str(std::string_view key) const;

    // 詰めた JSON（空白なし・鍵の順・`/` と非 ASCII はエスケープしない）。
    std::string dump() const;

    // JSON を読む。読めなければ ok=false。
    static Json parse(std::string_view text, bool* ok = nullptr);

    // 引数のオブジェクトが nem の値に変換できるか（数は整数だけ。小数が入っていれば false）。
    bool integersOnly() const;
};

} // namespace nem::assist
