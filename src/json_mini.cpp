#include "json_mini.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <locale>
#include <sstream>

namespace vna {

namespace {

void appendUtf8(uint32_t cp, std::string& out) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | ((cp >> 18) & 0x07u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

class JsonParser {
public:
    explicit JsonParser(const std::string& src) : src_(src) {}

    bool parse(JsonValue& out, std::string& err) {
        skipWs();
        if (!parseValue(out, err, 0)) {
            return false;
        }
        skipWs();
        if (pos_ != src_.size()) {
            err = "Unexpected trailing characters at offset " + std::to_string(pos_);
            return false;
        }
        return true;
    }

private:
    static constexpr int kMaxDepth = 128;

    void skipWs() {
        while (pos_ < src_.size()) {
            unsigned char c = static_cast<unsigned char>(src_[pos_]);
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool match(const char* lit) {
        size_t i = 0;
        while (lit[i] != '\0') {
            if (pos_ + i >= src_.size() || src_[pos_ + i] != lit[i]) {
                return false;
            }
            ++i;
        }
        pos_ += i;
        return true;
    }

    bool parseHex4(uint32_t& outHex, std::string& err) {
        if (pos_ + 4 > src_.size()) {
            err = "Incomplete \\uXXXX escape.";
            return false;
        }
        uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            char c = src_[pos_++];
            val <<= 4;
            if (c >= '0' && c <= '9') val |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') val |= static_cast<uint32_t>(10 + c - 'a');
            else if (c >= 'A' && c <= 'F') val |= static_cast<uint32_t>(10 + c - 'A');
            else {
                err = "Invalid hex digit in \\uXXXX escape.";
                return false;
            }
        }
        outHex = val;
        return true;
    }

    bool parseString(std::string& out, std::string& err) {
        if (pos_ >= src_.size() || src_[pos_] != '"') {
            err = "Expected '\"' at offset " + std::to_string(pos_);
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < src_.size()) {
            unsigned char c = static_cast<unsigned char>(src_[pos_++]);
            if (c == '"') {
                return true;
            }
            if (c < 0x20u) {
                err = "Unescaped control character in JSON string.";
                return false;
            }
            if (c == '\\') {
                if (pos_ >= src_.size()) {
                    err = "Unterminated escape sequence in JSON string.";
                    return false;
                }
                char esc = src_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!parseHex4(cp, err)) return false;
                        if (cp >= 0xD800u && cp <= 0xDBFFu) {
                            if (pos_ + 2 <= src_.size() && src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                                pos_ += 2;
                                uint32_t low = 0;
                                if (!parseHex4(low, err)) return false;
                                if (low >= 0xDC00u && low <= 0xDFFFu) {
                                    cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                                }
                            }
                        }
                        appendUtf8(cp, out);
                        break;
                    }
                    default:
                        err = std::string("Invalid escape sequence '\\") + esc + "'.";
                        return false;
                }
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        err = "Unterminated JSON string.";
        return false;
    }

    bool parseNumber(JsonValue& out, std::string& err) {
        size_t start = pos_;
        if (src_[pos_] == '-') ++pos_;
        if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            err = "Invalid JSON number at offset " + std::to_string(start);
            return false;
        }
        if (src_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }
        bool isFloat = false;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            isFloat = true;
            ++pos_;
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                err = "Invalid fraction in JSON number at offset " + std::to_string(start);
                return false;
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            isFloat = true;
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                err = "Invalid exponent in JSON number at offset " + std::to_string(start);
                return false;
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }

        std::string token = src_.substr(start, pos_ - start);
        std::istringstream iss(token);
        iss.imbue(std::locale::classic());
        if (!isFloat) {
            int64_t iv = 0;
            if ((iss >> iv) && iss.eof()) {
                out = JsonValue(iv);
                return true;
            }
        }
        std::istringstream dss(token);
        dss.imbue(std::locale::classic());
        double dv = 0.0;
        if (!(dss >> dv) || !std::isfinite(dv)) {
            err = "Out-of-range JSON number: " + token;
            return false;
        }
        out = JsonValue(dv);
        return true;
    }

    bool parseValue(JsonValue& out, std::string& err, int depth) {
        if (depth > kMaxDepth) {
            err = "JSON nesting too deep.";
            return false;
        }
        skipWs();
        if (pos_ >= src_.size()) {
            err = "Unexpected end of JSON input.";
            return false;
        }
        char c = src_[pos_];
        if (c == 'n') {
            if (!match("null")) {
                err = "Invalid literal at offset " + std::to_string(pos_);
                return false;
            }
            out = JsonValue(nullptr);
            return true;
        }
        if (c == 't') {
            if (!match("true")) {
                err = "Invalid literal at offset " + std::to_string(pos_);
                return false;
            }
            out = JsonValue(true);
            return true;
        }
        if (c == 'f') {
            if (!match("false")) {
                err = "Invalid literal at offset " + std::to_string(pos_);
                return false;
            }
            out = JsonValue(false);
            return true;
        }
        if (c == '"') {
            std::string s;
            if (!parseString(s, err)) return false;
            out = JsonValue(std::move(s));
            return true;
        }
        if (c == '[') {
            ++pos_;
            out = JsonValue::makeArray();
            skipWs();
            if (pos_ < src_.size() && src_[pos_] == ']') {
                ++pos_;
                return true;
            }
            while (true) {
                JsonValue elem;
                if (!parseValue(elem, err, depth + 1)) return false;
                out.push(std::move(elem));
                skipWs();
                if (pos_ < src_.size() && src_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < src_.size() && src_[pos_] == ']') {
                    ++pos_;
                    return true;
                }
                err = "Expected ',' or ']' in array at offset " + std::to_string(pos_);
                return false;
            }
        }
        if (c == '{') {
            ++pos_;
            out = JsonValue::makeObject();
            skipWs();
            if (pos_ < src_.size() && src_[pos_] == '}') {
                ++pos_;
                return true;
            }
            while (true) {
                skipWs();
                std::string key;
                if (!parseString(key, err)) return false;
                skipWs();
                if (pos_ >= src_.size() || src_[pos_] != ':') {
                    err = "Expected ':' after object key at offset " + std::to_string(pos_);
                    return false;
                }
                ++pos_;
                JsonValue val;
                if (!parseValue(val, err, depth + 1)) return false;
                out.set(key, std::move(val));
                skipWs();
                if (pos_ < src_.size() && src_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < src_.size() && src_[pos_] == '}') {
                    ++pos_;
                    return true;
                }
                err = "Expected ',' or '}' in object at offset " + std::to_string(pos_);
                return false;
            }
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return parseNumber(out, err);
        }
        err = std::string("Unexpected character '") + c + "' at offset " + std::to_string(pos_);
        return false;
    }

    const std::string& src_;
    size_t pos_ = 0;
};

void writeEscapedString(const std::string& s, std::ostringstream& oss) {
    oss << '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b"; break;
            case '\f': oss << "\\f"; break;
            case '\n': oss << "\\n"; break;
            case '\r': oss << "\\r"; break;
            case '\t': oss << "\\t"; break;
            default:
                if (c < 0x20u) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04X", static_cast<unsigned>(c));
                    oss << buf;
                } else {
                    oss << static_cast<char>(c);
                }
                break;
        }
    }
    oss << '"';
}

void writeValue(const JsonValue& v, std::ostringstream& oss) {
    switch (v.type()) {
        case JsonValue::Type::Null:
            oss << "null";
            break;
        case JsonValue::Type::Bool:
            oss << (v.asBool() ? "true" : "false");
            break;
        case JsonValue::Type::Int:
            oss << v.asInt();
            break;
        case JsonValue::Type::Double: {
            double d = v.asDouble();
            if (!std::isfinite(d)) {
                oss << "null";
            } else {
                if (d == 0.0) d = 0.0;  // avoid -0
                oss << std::setprecision(12) << d;
            }
            break;
        }
        case JsonValue::Type::String:
            writeEscapedString(v.asString(), oss);
            break;
        case JsonValue::Type::Array: {
            oss << '[';
            const auto& arr = v.asArray();
            for (size_t i = 0; i < arr.size(); ++i) {
                if (i > 0) oss << ',';
                writeValue(arr[i], oss);
            }
            oss << ']';
            break;
        }
        case JsonValue::Type::Object: {
            oss << '{';
            const auto& obj = v.asObject();
            for (size_t i = 0; i < obj.size(); ++i) {
                if (i > 0) oss << ',';
                writeEscapedString(obj[i].first, oss);
                oss << ':';
                writeValue(obj[i].second, oss);
            }
            oss << '}';
            break;
        }
    }
}

void writeValuePretty(const JsonValue& v, std::ostringstream& oss, int indent, int step) {
    switch (v.type()) {
        case JsonValue::Type::Null:
        case JsonValue::Type::Bool:
        case JsonValue::Type::Int:
        case JsonValue::Type::Double:
        case JsonValue::Type::String:
            writeValue(v, oss);
            break;
        case JsonValue::Type::Array: {
            const auto& arr = v.asArray();
            if (arr.empty()) {
                oss << "[]";
                break;
            }
            bool allScalar = true;
            for (const auto& el : arr) {
                if (el.isArray() || el.isObject()) {
                    allScalar = false;
                    break;
                }
            }
            if (allScalar && arr.size() <= 12) {
                oss << '[';
                for (size_t i = 0; i < arr.size(); ++i) {
                    if (i > 0) oss << ", ";
                    writeValue(arr[i], oss);
                }
                oss << ']';
                break;
            }
            oss << "[\n";
            for (size_t i = 0; i < arr.size(); ++i) {
                oss << std::string(static_cast<size_t>(indent + step), ' ');
                writeValuePretty(arr[i], oss, indent + step, step);
                if (i + 1 < arr.size()) oss << ',';
                oss << '\n';
            }
            oss << std::string(static_cast<size_t>(indent), ' ') << ']';
            break;
        }
        case JsonValue::Type::Object: {
            const auto& obj = v.asObject();
            if (obj.empty()) {
                oss << "{}";
                break;
            }
            oss << "{\n";
            for (size_t i = 0; i < obj.size(); ++i) {
                oss << std::string(static_cast<size_t>(indent + step), ' ');
                writeEscapedString(obj[i].first, oss);
                oss << ": ";
                writeValuePretty(obj[i].second, oss, indent + step, step);
                if (i + 1 < obj.size()) oss << ',';
                oss << '\n';
            }
            oss << std::string(static_cast<size_t>(indent), ' ') << '}';
            break;
        }
    }
}

}  // namespace

bool JsonValue::asBool(bool def) const {
    if (type_ == Type::Bool) return boolVal_;
    if (type_ == Type::Int) return intVal_ != 0;
    return def;
}

int64_t JsonValue::asInt(int64_t def) const {
    if (type_ == Type::Int) return intVal_;
    if (type_ == Type::Double && std::isfinite(doubleVal_)) return static_cast<int64_t>(doubleVal_);
    return def;
}

double JsonValue::asDouble(double def) const {
    if (type_ == Type::Double) return doubleVal_;
    if (type_ == Type::Int) return static_cast<double>(intVal_);
    return def;
}

void JsonValue::push(JsonValue val) {
    if (type_ != Type::Array) {
        type_ = Type::Array;
        arrVal_.clear();
    }
    arrVal_.push_back(std::move(val));
}

bool JsonValue::has(const std::string& key) const {
    return find(key) != nullptr;
}

const JsonValue* JsonValue::find(const std::string& key) const {
    if (type_ != Type::Object) return nullptr;
    for (const auto& kv : objVal_) {
        if (kv.first == key) {
            return &kv.second;
        }
    }
    return nullptr;
}

void JsonValue::set(const std::string& key, JsonValue val) {
    if (type_ != Type::Object) {
        type_ = Type::Object;
        objVal_.clear();
    }
    for (auto& kv : objVal_) {
        if (kv.first == key) {
            kv.second = std::move(val);
            return;
        }
    }
    objVal_.emplace_back(key, std::move(val));
}

bool parseJson(const std::string& text, JsonValue& out, std::string& err) {
    JsonParser p(text);
    return p.parse(out, err);
}

std::string serializeJson(const JsonValue& v) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    writeValue(v, oss);
    return oss.str();
}

std::string serializeJsonPretty(const JsonValue& v, int indentSpaces) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    writeValuePretty(v, oss, 0, std::max(0, indentSpaces));
    oss << '\n';
    return oss.str();
}

}  // namespace vna
