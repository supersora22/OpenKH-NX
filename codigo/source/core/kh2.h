#pragma once
// Formatos de KH2: contenedores BAR, textos, imágenes IMGD y tablas. Basado en OpenKh.Kh2 y OpenKh.Patcher.
#include "util.h"

struct BarEntry { int type = 0, link = 0; std::string name; Bytes data; };     // link distinto de 0: repite los datos de otra entrada
struct Bar { int motionset = 0; std::vector<BarEntry> entries; };
bool isBar(const Bytes& b);
Bar readBar(const Bytes& b);
Bytes writeBar(const Bar& b);
int barType(const std::string& name);           // -1 si no existe

// Posición de cada textura (o -1 si es un sonido) en el orden en que las lista la versión HD. Vacío si el archivo no lleva
std::vector<int32_t> scanKh2(const std::string& name, const Bytes& b);

// Cambia o añade mensajes: `yml` es la lista de OpenKH (id y un texto por idioma)
Bytes patchMessages(const Bytes& msg, const Bytes& yml, const std::string& language);

// Aplica un listpatch del tipo indicado ("atkp", "item"...)
bool knownList(const std::string& type);
Bytes patchList(const Bytes& table, const std::string& type, const Bytes& yml);

// Imagen a partir de un .png o un .imd
Bytes makeImgd(const Bytes& source, bool swizzled);
Bytes patchImgz(const Bytes& imgz, const std::vector<std::pair<int, Bytes>>& images);      // índice (0: el siguiente) e imagen
Bytes joinFac(const std::vector<Bytes>& images);
