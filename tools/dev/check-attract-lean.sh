#!/bin/sh
# Keeps `mister-gui --attract` lean (docs: _vnext/ATTRACT-MODE.md): src/host/attract/ may use the C++ standard library, POSIX and the Linux
# input headers, and nothing else. Two checks: every #include is on the allowed list, and the compiled objects reference nothing but
# libc and libstdc++ (no GUI, device or library code, no FreeType, libpng, ffmpeg).
set -eu
HERE=$(cd "$(dirname "$0")/../.." && pwd)
CROSS=${CROSS:-arm-unknown-linux-gnueabihf}
DIR="$HERE/src/host/attract"
OBJ=$(mktemp -d)
trap 'rm -rf "$OBJ"' EXIT
status=0

# 1. includes: standard headers (no dot, in angle brackets), POSIX/Linux headers (with a slash or known names) and our own attract/ headers
for file in "$DIR"/*.cpp "$DIR"/*.h; do
    grep -n '^[[:space:]]*#[[:space:]]*include' "$file" | while IFS= read -r line; do
        inc=$(printf '%s' "$line" | sed -e 's/^[0-9]*:[[:space:]]*#[[:space:]]*include[[:space:]]*//')
        case "$inc" in
            '"attract/'*'"') ;;
            '<'*'>')
                name=${inc#<}; name=${name%>}
                case "$name" in
                    *.h) case "$name" in
                            dirent.h|fcntl.h|poll.h|time.h|unistd.h|signal.h|errno.h|stdio.h|stdlib.h|string.h|linux/input.h|sys/file.h|sys/ioctl.h|sys/stat.h|sys/types.h) ;;
                            *) echo "attract-lean: $file: header not allowed: $inc" >&2; exit 3 ;;
                         esac ;;
                    */*) echo "attract-lean: $file: header not allowed: $inc" >&2; exit 3 ;;
                    *) ;;   # a C++ standard header: no extension
                esac ;;
            *) echo "attract-lean: $file: include not allowed: $inc" >&2; exit 3 ;;
        esac
    done || status=1
done

# 2. symbols: what the objects need from outside must come from the C and C++ runtime
for source in "$DIR"/*.cpp; do
    object="$OBJ/$(basename "$source" .cpp).o"
    "$CROSS-g++" -std=gnu++14 -O2 -fPIC -I"$HERE/src/host" -c "$source" -o "$object"
    bad=$("$CROSS-nm" -u -C "$object" | sed 's/^ *U //' | grep -v -E '^(attract::|(VTT|vtable|typeinfo|typeinfo name) for (std::|__cxxabiv1)|std::|operator (new|delete)|__cxa_|__gxx_|__aeabi_|__stack_chk|_Unwind_|_GLOBAL_OFFSET|vtable for __cxxabiv1|typeinfo for (std::|__cxxabiv1)|typeinfo name for (std::|__cxxabiv1)|__dso_handle|__gnu_cxx::|__cxxabiv1::|__ctype)' | grep -E '::|[A-Z][a-z]' || true)
    if [ -n "$bad" ]; then
        echo "attract-lean: $(basename "$source") references code outside the runtime:" >&2
        printf '%s\n' "$bad" >&2
        status=1
    fi
done
[ "$status" -eq 0 ] && echo "attract-lean: ok"
exit "$status"
