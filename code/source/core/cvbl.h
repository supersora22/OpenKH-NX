#pragma once
// KH1's HD models (.cvbl).
#include "util.h"

// The Switch version only draws triangle strips that start with exactly two vertices marked as "no triangle".
// Tools for the PC version mark them one by one, and then triangles go missing and others show up stretched.
// Rewrites those strips so that they draw exactly the same everywhere. Returns true if it changed something;
// what isn't a well-formed .cvbl is left alone.
bool fixStrips(Bytes& cvbl);
