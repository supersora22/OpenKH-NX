#pragma once
// Updates the app itself from its repository's Releases.
#include "builder.h"
#include "net.h"

struct AppRelease { std::string version; Bytes nro; };
std::string latestVersion(const Connector& net);                    // from the name of the latest release's tag, without downloading it. Empty if it has no version
AppRelease fetchApp(const Connector& net, const Progress& cb);     // downloads the latest published version and checks it
std::string nroVersion(const Bytes& nro);                          // throws Error if it isn't a complete .nro of this app
bool newerVersion(const std::string& a, const std::string& b);     // a is later than b
