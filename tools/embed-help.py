#!/usr/bin/env python3
# Turns docs/help/*.md into the content of build/.../HelpData.cpp: the guides that GET /api/v1/help serves (and the MCP help tools).
# Each file starts with a front matter of title, summary and (optional) github, the path of the longer document in the repository.
import sys
from pathlib import Path

REPO = "https://github.com/pat-east/mister-pats-gui/blob/main/"


def parse(path):
    text = path.read_text(encoding="utf-8")
    if not text.startswith("---\n"):
        sys.exit(f"{path}: front matter missing")
    end = text.index("\n---\n", 4)
    meta = {}
    for line in text[4:end].splitlines():
        key, _, value = line.partition(":")
        meta[key.strip()] = value.strip()
    for need in ("title", "summary"):
        if not meta.get(need):
            sys.exit(f"{path}: {need} missing")
    body = text[end + 5:].lstrip("\n")
    url = REPO + meta["github"] if meta.get("github") else ""
    return path.stem, meta["title"], meta["summary"], url, body


def literal(text):
    data = text.encode("utf-8")
    return ", ".join(f"0x{b:02x}" for b in data) + (", " if data else "") + "0x00"


def main():
    files = sorted(Path(sys.argv[1]).glob("*.md"))
    topics = [parse(f) for f in files]
    with Path(sys.argv[2]).open("w", encoding="ascii", newline="\n") as out:
        out.write('#include "api/HelpData.h"\n\nnamespace api {\nnamespace {\n')
        for i, t in enumerate(topics):
            for n, part in enumerate(t[:5]):
                out.write(f"const unsigned char k{i}_{n}[] = {{{literal(part)}}};\n")
        out.write("}  // namespace\n\nstd::vector<HelpTopic> embeddedHelp() {\n    std::vector<HelpTopic> topics;\n")
        for i, _ in enumerate(topics):
            args = ", ".join(f"reinterpret_cast<const char *>(k{i}_{n})" for n in range(5))
            out.write(f"    topics.push_back({{{args}}});\n")
        out.write("    return topics;\n}\n\n}  // namespace api\n")


main()
