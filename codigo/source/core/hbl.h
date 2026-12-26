#pragma once
#include "util.h"

// Permiso para leer los datos de otro programa. Los homebrew heredan los de hbloader (atmosphere/hbl.nsp), que lleva en su
// main.npdm la lista de programas cuyo romfs puede abrir ("content_owner_ids").
bool hblCanRead(const Bytes& nsp, uint64_t program);
// Añade `program` a la lista. El archivo no cambia de tamaño. Lanza Error si el formato no es el esperado.
void hblAllow(Bytes& nsp, uint64_t program);
// Archivo que usa Atmosphère, contando con override_config.ini
std::string hblPath(const std::string& sd);
