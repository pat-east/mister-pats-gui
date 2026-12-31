#!/usr/bin/env python3
# Turns assets/bios-catalog.tsv into a byte array the build links in: the BIOS catalog is part of the binary, so an update (which replaces the binary
# and nothing else) always brings the catalog that belongs to it. Source: tools/dev/bios-db-to-tsv.py.
import sys
from pathlib import Path


def main():
    source = Path(sys.argv[1]).read_bytes()
    output = Path(sys.argv[2])
    with output.open("w", encoding="ascii", newline="\n") as target:
        target.write('#include "api/BiosCatalogData.h"\n\nnamespace api {\nnamespace {\nconst unsigned char kBiosCatalog[] = {\n')
        for offset in range(0, len(source), 16):
            target.write("    " + ", ".join(f"0x{value:02x}" for value in source[offset:offset + 16]) + ",\n")
        target.write("    0x00,\n};\n}  // namespace\n\n")
        target.write(f"std::string embeddedBiosCatalog() {{ return std::string(reinterpret_cast<const char *>(kBiosCatalog), {len(source)}); }}\n\n}}  // namespace api\n")


main()
