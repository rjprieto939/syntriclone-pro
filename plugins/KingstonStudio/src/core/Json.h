// JSON minimo (sin dependencias) y proyectos de la Kingston en .json
#pragma once
#include "core/Project.h"
#include <utility>

namespace kingston
{
struct Json
{
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    double n = 0; std::string s; std::vector<Json> a; std::vector<std::pair<std::string, Json>> o;
    Json() = default;
    Json (double v) : type (Number), n (v) {}
    Json (int v) : type (Number), n (v) {}
    Json (bool v) : type (Bool), n (v) {}
    Json (std::string v) : type (String), s (std::move (v)) {}
    Json (const char* v) : type (String), s (v) {}
    static Json array() { Json j; j.type = Array; return j; }
    static Json object() { Json j; j.type = Object; return j; }
    void set (const std::string& k, Json v) { type = Object; o.emplace_back (k, std::move (v)); }
    const Json* get (const std::string& k) const { for (auto& e : o) if (e.first == k) return &e.second; return nullptr; }
    double num (const std::string& k, double d) const { auto* j = get (k); return j && (j->type == Number || j->type == Bool) ? j->n : d; }
    std::string str (const std::string& k, const std::string& d = {}) const { auto* j = get (k); return j && j->type == String ? j->s : d; }
    std::string dump (int depth = 0) const;
    static bool parse (const std::string& text, Json& out, std::string& error);
};

extern const char* const kKnobIds[kNumKnobs];
Json patchToJson (const Patch& p);
Patch patchFromJson (const Json& j);
Json projectToJson (const Project& p);
bool projectFromJson (const Json& j, Project& p, std::string& error);
}
