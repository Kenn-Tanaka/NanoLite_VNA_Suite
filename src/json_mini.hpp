#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace vna {

class JsonValue {
public:
    enum class Type {
        Null,
        Bool,
        Int,
        Double,
        String,
        Array,
        Object
    };

    using ArrayType = std::vector<JsonValue>;
    using ObjectType = std::vector<std::pair<std::string, JsonValue>>;

    JsonValue() = default;
    JsonValue(std::nullptr_t) : type_(Type::Null) {}
    JsonValue(bool b) : type_(Type::Bool), boolVal_(b) {}
    JsonValue(int i) : type_(Type::Int), intVal_(i) {}
    JsonValue(int64_t i) : type_(Type::Int), intVal_(i) {}
    JsonValue(size_t i) : type_(Type::Int), intVal_(static_cast<int64_t>(i)) {}
    JsonValue(double d) : type_(Type::Double), doubleVal_(d) {}
    JsonValue(const char* s) : type_(Type::String), strVal_(s ? s : "") {}
    JsonValue(std::string s) : type_(Type::String), strVal_(std::move(s)) {}

    static JsonValue makeArray() {
        JsonValue v;
        v.type_ = Type::Array;
        return v;
    }

    static JsonValue makeObject() {
        JsonValue v;
        v.type_ = Type::Object;
        return v;
    }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isInt() const { return type_ == Type::Int; }
    bool isNumber() const { return type_ == Type::Int || type_ == Type::Double; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool asBool(bool def = false) const;
    int64_t asInt(int64_t def = 0) const;
    double asDouble(double def = 0.0) const;
    const std::string& asString() const { return strVal_; }
    const ArrayType& asArray() const { return arrVal_; }
    ArrayType& asArray() { return arrVal_; }
    const ObjectType& asObject() const { return objVal_; }
    ObjectType& asObject() { return objVal_; }

    void push(JsonValue val);
    bool has(const std::string& key) const;
    const JsonValue* find(const std::string& key) const;
    void set(const std::string& key, JsonValue val);

private:
    Type type_ = Type::Null;
    bool boolVal_ = false;
    int64_t intVal_ = 0;
    double doubleVal_ = 0.0;
    std::string strVal_;
    ArrayType arrVal_;
    ObjectType objVal_;
};

bool parseJson(const std::string& text, JsonValue& out, std::string& err);
std::string serializeJson(const JsonValue& v);
std::string serializeJsonPretty(const JsonValue& v, int indentSpaces = 2);

}  // namespace vna
