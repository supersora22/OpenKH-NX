#pragma once
// KH2 formats: BAR containers, texts, IMGD images and tables. Based on OpenKh.Kh2 and OpenKh.Patcher.
#include "util.h"

struct BarEntry { int type = 0, link = 0; std::string name; Bytes data; };     // link other than 0: repeats the data of another entry
struct Bar { int motionset = 0; std::vector<BarEntry> entries; };
bool isBar(const Bytes& b);
Bar readBar(const Bytes& b);
Bytes writeBar(const Bar& b);
int barType(const std::string& name);           // -1 if it doesn't exist

// Position of each texture (or -1 if it is a sound) in the order the HD version lists them. Empty if the file has none
std::vector<int32_t> scanKh2(const std::string& name, const Bytes& b);

// Changes or adds messages: `yml` is OpenKH's list (id and one text per language)
Bytes patchMessages(const Bytes& msg, const Bytes& yml, const std::string& language);

// Applies a listpatch of the given type ("atkp", "item"...)
bool knownList(const std::string& type);
Bytes patchList(const Bytes& table, const std::string& type, const Bytes& yml);

// Image from a .png or an .imd
Bytes makeImgd(const Bytes& source, bool swizzled);
Bytes patchImgz(const Bytes& imgz, const std::vector<std::pair<int, Bytes>>& images);      // index (0: the next one) and image
Bytes joinFac(const std::vector<Bytes>& images);
