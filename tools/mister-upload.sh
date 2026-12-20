#!/bin/sh
# Sends a game or BIOS file to the MiSTer through the API (docs/API.md, "Installing, renaming and deleting games").
#
#   MISTER_TOKEN=K7M29QXA tools/mister-upload.sh <host:port> <file> <systemId> <storageId> [folder]
#   MISTER_TOKEN=K7M29QXA tools/mister-upload.sh <host:port> <file> bios <biosId> [replace]
#
# Needs "Allow managing games" on the MiSTer. The file goes in parts of 64 MiB. If it breaks off, the upload stays open: the script prints its id, and
# GET /uploads/<id> says the offset to send the rest from (docs/API.md). curl, tail, head and sed are all it needs.
set -eu
[ $# -ge 4 ] || { sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }
[ -n "${MISTER_TOKEN:-}" ] || { echo "Set MISTER_TOKEN to the token shown in Settings > System > API." >&2; exit 2; }
HOST=$1; FILE=$2; SYSTEM=$3; STORAGE=$4; EXTRA=${5:-}
[ -f "$FILE" ] || { echo "No such file: $FILE" >&2; exit 2; }
SIZE=$(wc -c < "$FILE" | tr -d ' ')
NAME=$(basename "$FILE")
BASE="http://$HOST/api/v1"
AUTH="Authorization: Bearer $MISTER_TOKEN"
if [ "$SYSTEM" = bios ]; then
    REPLACE=false
    if [ "$EXTRA" = replace ]; then REPLACE=true; fi
    BODY="{\"kind\":\"bios\",\"biosId\":\"$STORAGE\",\"sizeBytes\":$SIZE,\"replace\":$REPLACE}"
else
    FOLDER=
    if [ -n "$EXTRA" ]; then FOLDER=",\"folder\":\"$EXTRA\""; fi
    BODY="{\"systemId\":\"$SYSTEM\",\"storageId\":\"$STORAGE\",\"name\":\"$NAME\",\"sizeBytes\":$SIZE$FOLDER}"
fi
ANSWER=$(curl -sS --fail-with-body -X POST -H "$AUTH" -H "Content-Type: application/json" -d "$BODY" "$BASE/uploads") || { echo "$ANSWER" >&2; exit 1; }
ID=$(printf '%s' "$ANSWER" | sed -n 's/.*"id":"\([^"]*\)".*/\1/p')
[ -n "$ID" ] || { echo "$ANSWER" >&2; exit 1; }
OFFSET=0
while [ "$OFFSET" -lt "$SIZE" ]; do
    printf '\r%s of %s bytes' "$OFFSET" "$SIZE"
    ANSWER=$(tail -c +$((OFFSET + 1)) "$FILE" | head -c 67108864 | curl -sS --fail-with-body -X PATCH -H "$AUTH" -H "Upload-Offset: $OFFSET" -H "Content-Type: application/offset+octet-stream" --data-binary @- "$BASE/uploads/$ID") || { echo; echo "$ANSWER" >&2; echo "Upload $ID stays open; ask GET $BASE/uploads/$ID for its offset" >&2; exit 1; }
    OFFSET=$(printf '%s' "$ANSWER" | sed -n 's/.*"offset":\([0-9]*\).*/\1/p')
done
printf '\r%s of %s bytes\n' "$SIZE" "$SIZE"
printf '%s\n' "$ANSWER"
