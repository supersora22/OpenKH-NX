#pragma once
// Birth by Sleep containers: .arc, .tm2 and .pmo.
#include "util.h"

struct ArcEntry {
    std::string name;
    uint32_t directory = 0;     // not 0: link to another file, without data
    Bytes data;
    size_t offset = 0;          // position of the data in the .arc that was read
};
bool isArc(const Bytes& b);
std::vector<ArcEntry> readArc(const Bytes& b, bool withData = true);
Bytes writeArc(const std::vector<ArcEntry>& e);

// Positions of a file's SD textures, in the order the game lists them.
std::vector<int32_t> scanTextures(const Bytes& b);

// HD texture table that an .arc can have after its last file: name (32 bytes) and position of the SD texture
// (4 bytes) for each one. If there is one, it is removed from `b` and returned; otherwise the list is empty.
struct TextureSlot { std::string name; int32_t offset; };
std::vector<TextureSlot> takeTextureTable(Bytes& b);

// Where the texture that was at `off` in `old` is now, inside `now`. -1 if it no longer exists.
int32_t remapTexture(const Bytes& old, const Bytes& now, int32_t off);
