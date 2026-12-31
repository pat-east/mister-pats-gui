#!/bin/sh
# The API tests of the companion project (../mister-pats-companion/src).
#   tools/dev/api-test.sh              against an API service started on this computer
#   tools/dev/api-test.sh URL TOKEN    against a running one, for example http://192.168.64.163:8080 (reading tests only)
set -eu
cd "$(dirname "$0")/../.."
companion=../mister-pats-companion/src
[ -f "$companion/package.json" ] || { echo "companion project not found: $companion" >&2; exit 2; }
if [ "$#" -eq 2 ]; then
    MISTER_API_URL=$1 MISTER_API_TOKEN=$2 npm --prefix "$companion" test --silent
    exit
fi
mkdir -p build/check src/api/build/run
make -j8 -C src/api > build/check/api.log 2>&1 || { grep -E 'error:' build/check/api.log | head; exit 1; }
printf 'token=K7M29QXA\nport=8089\ncontrol=0\nmanage=0\nmcp=1\n' > src/api/build/run/api.txt
src/api/build/api-service --api-service --config src/api/build/run/api.txt --state-dir src/api/build/run/state > build/check/api-service.log 2>&1 &
pid=$!
trap 'kill $pid 2>/dev/null || :' EXIT
sleep 1
MISTER_API_URL=http://127.0.0.1:8089 MISTER_API_TOKEN=K7M29QXA npm --prefix "$companion" test --silent
