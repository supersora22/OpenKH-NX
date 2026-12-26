#include "kh1.h"
#include "yamldoc.h"
#include <cstdlib>
#include <cstring>

void patchArdNames(Bytes& b, const std::map<int, std::string>& names) {
    const size_t Slots = 32, Name = 32, Head = 4 + (Slots + 1) * 4;
    bool ok = b.size() >= Head && rd<uint32_t>(b, 0) == Slots && rd<uint32_t>(b, 4) >= Head;
    for (size_t i = 0; ok && i < Slots; i++) ok = rd<uint32_t>(b, 4 + i * 4) <= rd<uint32_t>(b, 8 + i * 4) && rd<uint32_t>(b, 4 + i * 4) <= b.size();
    size_t from = ok ? rd<uint32_t>(b, 4 + 5 * 4) : 0, to = ok ? rd<uint32_t>(b, 4 + 6 * 4) : 0;     // la lista es la entrada 5
    if (!ok || to <= from || (to - from) % Name || to > b.size()) throw Error(T("no es un .ard de KH1"));
    for (auto& n : names) {
        if (n.first < 0 || (size_t)n.first >= (to - from) / Name) throw Error(fmt(T("no existe el recurso %d: solo hay %d"), n.first, (int)((to - from) / Name)));
        bool good = !n.second.empty() && n.second.size() < Name;
        for (unsigned char c : n.second) good &= c < 0x80;
        if (!good) throw Error(T("nombre de recurso no válido: ") + n.second);
        uint8_t* p = &b[from + n.first * Name];
        memset(p, 0, Name);
        memcpy(p, n.second.data(), n.second.size());
    }
}

std::map<int, std::string> readIndexedNames(const Bytes& yml) {
    std::map<int, std::string> r;
    YamlDoc d(yml, T("lista de recursos"));
    if (d.root() && d.root()->type != YAML_MAPPING_NODE) throw Error(T("la lista de recursos está mal escrita"));
    d.pairs(d.root(), [&](const std::string& k, yaml_node_t* v) {
        char* end;
        long n = strtol(k.c_str(), &end, 10);
        if (k.empty() || *end || v->type != YAML_SCALAR_NODE) throw Error(T("la lista de recursos está mal escrita"));
        r[(int)n] = d.text(v);
    });
    return r;
}
