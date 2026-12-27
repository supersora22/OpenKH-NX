#pragma once
#include "util.h"

// Permission to read another program's data. Homebrew inherits hbloader's (atmosphere/hbl.nsp), whose
// main.npdm has the list of programs whose romfs it can open ("content_owner_ids").
bool hblCanRead(const Bytes& nsp, uint64_t program);
// Adds the missing ones to the list. Throws Error if the format isn't the expected one.
void hblAllow(Bytes& nsp, const std::vector<uint64_t>& programs);
// File Atmosphère uses, taking override_config.ini into account
std::string hblPath(const std::string& sd);
