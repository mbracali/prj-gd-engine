// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// A small JSON value for The Jam!'s own files (controllers.json): parse and
// write, objects keep their keys' order. Numbers are doubles.
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace gd00 {

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(bool b) : type_(Type::Bool), b_(b) {}
    Json(double n) : type_(Type::Number), n_(n) {}
    Json(int n) : type_(Type::Number), n_(n) {}
    Json(const char* s) : type_(Type::String), s_(s) {}
    Json(std::string s) : type_(Type::String), s_(std::move(s)) {}
    static Json array() { Json j; j.type_ = Type::Array; return j; }
    static Json object() { Json j; j.type_ = Type::Object; return j; }

    Type type() const { return type_; }
    bool isObject() const { return type_ == Type::Object; }
    bool isArray() const { return type_ == Type::Array; }

    bool asBool(bool fallback = false) const { return type_ == Type::Bool ? b_ : fallback; }
    double asNumber(double fallback = 0) const { return type_ == Type::Number ? n_ : fallback; }
    int asInt(int fallback = 0) const { return type_ == Type::Number ? int(n_) : fallback; }
    const std::string& asString() const { return s_; }

    // Arrays.
    size_t size() const { return type_ == Type::Array ? items_.size() : type_ == Type::Object ? members_.size() : 0; }
    const Json& operator[](size_t i) const;
    void push(Json v) { items_.push_back(std::move(v)); }

    // Objects: get() returns a null value when missing.
    const Json& get(const std::string& key) const;
    bool has(const std::string& key) const;
    void set(const std::string& key, Json v);
    const std::vector<std::pair<std::string, Json>>& members() const { return members_; }

    // Parses `text`; false (and `error` set) on bad JSON.
    static bool parse(const std::string& text, Json& out, std::string* error = nullptr);
    // Pretty-printed, two spaces.
    std::string dump(int indent = 0) const;
    std::string dumpFlat() const;  // on one line

private:
    Type type_ = Type::Null;
    bool b_ = false;
    double n_ = 0;
    std::string s_;
    std::vector<Json> items_;
    std::vector<std::pair<std::string, Json>> members_;
};

}  // namespace gd00
