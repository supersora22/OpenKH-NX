#pragma once
// Contenedores de Birth by Sleep: .arc, .tm2 y .pmo.
#include "util.h"

struct ArcEntry {
    std::string name;
    uint32_t directory = 0;     // distinto de 0: enlace a otro archivo, sin datos
    Bytes data;
    size_t offset = 0;          // posicion de los datos en el .arc leido
};
bool isArc(const Bytes& b);
std::vector<ArcEntry> readArc(const Bytes& b, bool withData = true);
Bytes writeArc(const std::vector<ArcEntry>& e);

// Posiciones de las texturas SD de un archivo, en el orden en que las lista el juego.
std::vector<int32_t> scanTextures(const Bytes& b);

// Tabla de texturas HD que puede llevar un .arc detrás de su último archivo: nombre (32 bytes) y posición de la textura SD
// (4 bytes) por cada una. Si la lleva, la quita de `b` y la devuelve; si no, devuelve una lista vacía.
struct TextureSlot { std::string name; int32_t offset; };
std::vector<TextureSlot> takeTextureTable(Bytes& b);

// Donde queda, dentro de `now`, la textura que en `old` estaba en `off`. -1 si ya no existe.
int32_t remapTexture(const Bytes& old, const Bytes& now, int32_t off);
