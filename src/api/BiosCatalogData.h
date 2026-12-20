#pragma once

// assets/bios-catalog.tsv as built in (tools/embed-bios-catalog.py). The catalog is in the binary on purpose: an update replaces the binary and nothing
// else, so a file next to it would stay old. Format: src/api/Bios.h.

#include <string>

namespace api {

std::string embeddedBiosCatalog();

}  // namespace api
