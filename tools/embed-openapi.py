#!/usr/bin/env python3
# Turns docs/openapi.yaml into src/api/OpenApiData.cpp's content: the contract the running build serves at GET /api/v1/openapi.yaml.
import sys
from pathlib import Path


def main():
    source = Path(sys.argv[1]).read_bytes()
    output = Path(sys.argv[2])
    with output.open("w", encoding="ascii", newline="\n") as target:
        target.write('#include "api/OpenApiData.h"\n\nnamespace api {\nnamespace {\nconst unsigned char kOpenApi[] = {\n')
        for offset in range(0, len(source), 16):
            target.write("    " + ", ".join(f"0x{value:02x}" for value in source[offset:offset + 16]) + ",\n")
        target.write("    0x00,\n};\n}  // namespace\n\n")
        target.write(f"std::string embeddedOpenApi() {{ return std::string(reinterpret_cast<const char *>(kOpenApi), {len(source)}); }}\n\n}}  // namespace api\n")


main()
