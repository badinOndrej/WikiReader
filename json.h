#ifndef WIKI_READER_JSON_H
#define WIKI_READER_JSON_H

#include <map>
#include <string>
#include <vector>

struct JsonValue
{
    enum Type
    {
        TYPE_NULL,
        TYPE_BOOL,
        TYPE_NUMBER,
        TYPE_STRING,
        TYPE_ARRAY,
        TYPE_OBJECT
    };

    Type type;
    bool bool_val;
    double num_val;
    std::string str_val;
    std::vector<JsonValue> arr_val;
    std::map<std::string, JsonValue> obj_val;

    JsonValue() : type(TYPE_NULL), bool_val(false), num_val(0.0) {}

    bool is_null() const { return type == TYPE_NULL; }
    bool is_bool() const { return type == TYPE_BOOL; }
    bool is_number() const { return type == TYPE_NUMBER; }
    bool is_string() const { return type == TYPE_STRING; }
    bool is_array() const { return type == TYPE_ARRAY; }
    bool is_object() const { return type == TYPE_OBJECT; }

    const JsonValue *get(const std::string &key) const
    {
        if (type != TYPE_OBJECT) return NULL;
        std::map<std::string, JsonValue>::const_iterator it = obj_val.find(key);
        if (it == obj_val.end()) return NULL;
        return &it->second;
    }

    std::string get_string(const std::string &key, const std::string &def = "") const
    {
        const JsonValue *v = get(key);
        if (!v || !v->is_string()) return def;
        return v->str_val;
    }

    int get_int(const std::string &key, int def = 0) const
    {
        const JsonValue *v = get(key);
        if (!v) return def;
        if (v->is_number()) return (int)v->num_val;
        if (v->is_string()) return atoi(v->str_val.c_str());
        return def;
    }

    bool get_bool(const std::string &key, bool def = false) const
    {
        const JsonValue *v = get(key);
        if (!v) return def;
        if (v->is_bool()) return v->bool_val;
        if (v->is_number()) return v->num_val != 0.0;
        return def;
    }
};

bool json_parse(const std::string &input, JsonValue &out, std::string *err_out = NULL);
std::string json_escape_string(const std::string &s);

#endif // WIKI_READER_JSON_H
