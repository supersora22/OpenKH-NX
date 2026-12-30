#pragma once
// Reads YAML with libyaml
#include "util.h"
#include <cstring>
#include <yaml.h>

struct YamlDoc {
    yaml_parser_t p; yaml_document_t d; bool ok = false;
    YamlDoc(const Bytes& b, const std::string& name) {
        if (!yaml_parser_initialize(&p)) throw Error(T("Out of memory"));
        // An empty file has no pointer, and libyaml closes the whole app if it gets a null one
        yaml_parser_set_input_string(&p, b.empty() ? (const yaml_char_t*)"" : b.data(), b.size());
        ok = yaml_parser_load(&p, &d);
        if (!ok) {
            std::string e = fmt(T("malformed %s, line %d: %s"), name.c_str(), (int)p.problem_mark.line + 1, p.problem ? p.problem : "error");
            yaml_parser_delete(&p);
            throw Error(e);
        }
    }
    YamlDoc(const YamlDoc&) = delete;
    YamlDoc& operator=(const YamlDoc&) = delete;
    ~YamlDoc() { yaml_document_delete(&d); yaml_parser_delete(&p); }
    yaml_node_t* root() { return yaml_document_get_root_node(&d); }
    yaml_node_t* get(yaml_node_t* m, const char* key) {
        yaml_node_t* r = nullptr;       // if the key is repeated the last one counts, as in OpenKH
        if (!m || m->type != YAML_MAPPING_NODE) return r;
        for (auto* q = m->data.mapping.pairs.start; q < m->data.mapping.pairs.top; q++) {
            auto* k = yaml_document_get_node(&d, q->key);
            if (k && k->type == YAML_SCALAR_NODE && !strcmp((char*)k->data.scalar.value, key)) r = yaml_document_get_node(&d, q->value);
        }
        return r;
    }
    std::string text(yaml_node_t* n) {
        if (!n || n->type != YAML_SCALAR_NODE) return "";
        std::string s((char*)n->data.scalar.value, n->data.scalar.length);
        if (n->data.scalar.style == YAML_PLAIN_SCALAR_STYLE && (s == "~" || s == "null")) return "";
        return s;
    }
    std::string str(yaml_node_t* m, const char* k) { return text(get(m, k)); }
    bool flag(yaml_node_t* m, const char* k) { std::string s = toLower(str(m, k)); return s == "true" || s == "yes" || s == "on"; }
    template <class F> void each(yaml_node_t* n, F f) {
        if (!n || n->type != YAML_SEQUENCE_NODE) return;
        for (auto* i = n->data.sequence.items.start; i < n->data.sequence.items.top; i++) f(yaml_document_get_node(&d, *i));
    }
    // Key-value pairs, in order
    template <class F> void pairs(yaml_node_t* n, F f) {
        if (!n || n->type != YAML_MAPPING_NODE) return;
        for (auto* q = n->data.mapping.pairs.start; q < n->data.mapping.pairs.top; q++) f(text(yaml_document_get_node(&d, q->key)), yaml_document_get_node(&d, q->value));
    }
};
