#!/bin/sh
# Standalone MiSTer installer. No release data is evaluated as shell code.
set -eu
umask 077
ROOT=/media/fat/mister-pat
LINK=$ROOT/mister-pats-gui.so
API=https://api.github.com/repos/pat-east/mister-pats-gui/releases/latest
BASE=https://github.com/pat-east/mister-pats-gui/releases/download
MODE=${1:-install}
case "$MODE" in install|--migrate-legacy) :;; *) echo "unknown option: $MODE" >&2; exit 2;; esac
[ "$#" -le 1 ] || { echo 'too many arguments' >&2; exit 2; }
fail() { printf '\n[STOP] MiSTer Pat update: %s\n' "$*" >&2; exit 1; }
for tool in sha256sum od mktemp readlink awk sleep; do command -v "$tool" >/dev/null 2>&1 || fail "missing $tool"; done
[ -w /media/fat ] || fail '/media/fat is not writable'
mkdir -p "$ROOT" || fail "cannot create $ROOT"
[ -d "$ROOT" ] && [ ! -L "$ROOT" ] || fail "unsafe installation root: $ROOT"
LOCK=$ROOT/.update-lock
OWN_LOCK=0
STAGE=
cleanup() {
    status=$?
    if [ -n "$STAGE" ]; then rm -rf "$STAGE"; fi
    rm -f "$ROOT/MiSTer_gui.new-$$" "$ROOT/MiSTer_gui.previous.new-$$"
    if [ "$OWN_LOCK" -eq 1 ]; then rm -f "$LOCK/owner"; rmdir "$LOCK" || :; fi
    exit "$status"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
boot_id() { cat /proc/sys/kernel/random/boot_id; }
acquire_lock() {
    boot=$(boot_id) || fail 'cannot read boot ID'
    [ -n "$boot" ] || fail 'empty boot ID'
    attempt=0
    while [ "$attempt" -lt 2 ]; do
        if mkdir "$LOCK" 2>/dev/null; then
            OWN_LOCK=1
            printf 'pid=%s\nboot=%s\n' "$$" "$boot" > "$LOCK/owner" || fail 'cannot write lock owner'
            return
        fi
        [ -d "$LOCK" ] && [ ! -L "$LOCK" ] || fail "unsafe update lock: $LOCK"
        [ -r "$LOCK/owner" ] || fail "unreadable update lock; inspect $LOCK"
        owner=$(cat "$LOCK/owner")
        pid=$(printf '%s\n' "$owner" | sed -n '1s/^pid=\([0-9][0-9]*\)$/\1/p')
        oldboot=$(printf '%s\n' "$owner" | sed -n '2s/^boot=\([0-9a-f-][0-9a-f-]*\)$/\1/p')
        [ -n "$pid" ] && [ "$pid" -gt 0 ] && [ "${#oldboot}" -eq 36 ] || fail "malformed update lock; inspect $LOCK"
        if [ "$oldboot" = "$boot" ] && kill -0 "$pid" 2>/dev/null; then fail 'update already running'; fi
        rm -f "$LOCK/owner" && rmdir "$LOCK" || fail "cannot remove stale lock $LOCK"
        attempt=$((attempt+1))
    done
    fail 'cannot acquire update lock'
}
valid_version() {
    printf '%s\n' "$1" | awk -F. 'NF!=3 {exit 1} {for(i=1;i<=3;i++) if($i !~ /^(0|[1-9][0-9]*)$/ || $i+0>65535) exit 1}'
}
active_target() {
    [ -L "$ROOT/mister-pats-gui.so" ] || return 1
    target=$(readlink "$ROOT/mister-pats-gui.so") || return 1
    case "$target" in mister-pats-gui-*.so) :;; *) return 1;; esac
    active_version=${target#mister-pats-gui-}; active_version=${active_version%.so}
    valid_version "$active_version" && [ -f "$ROOT/$target" ] && [ ! -L "$ROOT/$target" ]
}
elf() { [ "$(od -An -tx1 -N4 "$1" | tr -d ' \n')" = 7f454c46 ]; }
sha() { sha256sum "$1" | awk '{print $1}'; }
verify_sha() { [ "$(sha "$1")" = "$2" ]; }
ini_value() {
    awk -v wanted="$1" '
        function trim(s) {sub(/^[ \t\r]+/, "", s); sub(/[ \t\r]+$/, "", s); return s}
        /^[ \t]*\[/ { section=trim($0); next }
        section=="[MiSTer]" {
            line=$0; sub(/^[ \t]*/, "", line)
            if(line=="" || line ~ /^[#;]/) next
            equals=index(line,"="); if(!equals) next
            if(trim(substr(line,1,equals-1))==wanted)
                value=trim(substr(line,equals+1))
        }
        END {print value}
    ' "$INI" 2>/dev/null
}
copy_checked() {
    from=$1; to=$2; expected=$3
    rm -f "$to" || fail "cannot clear staging path $to"
    [ ! -L "$to" ] || fail "symlink at destination $to"
    cp "$from" "$to" || fail "cannot copy $to"
    chmod 755 "$to" || fail "cannot chmod $to"
    [ "$(sha "$to")" = "$expected" ] || fail "hash differs after copy: $to"
}
acquire_lock
mkdir -p "$ROOT/icons" "$ROOT/tab-icons" "$ROOT/fonts" "$ROOT/gamesdb" "$ROOT/logs" "$ROOT/.update-staging" || fail 'cannot create installation folders'
for dir in "$ROOT/.update-staging"; do
    [ -d "$dir" ] && [ ! -L "$dir" ] || fail "unsafe directory: $dir"
done
ROUTINE=0
newest=
newest_version=
if [ "$MODE" = install ]; then
    for path in "$ROOT"/mister-pats-gui-*.so; do
        [ -f "$path" ] && [ ! -L "$path" ] || continue
        name=${path##*/}
        version=${name#mister-pats-gui-}; version=${version%.so}
        valid_version "$version" || continue
        if [ -z "$newest_version" ] || [ "$(awk -v a="$newest_version" -v b="$version" 'BEGIN {split(a,x,".");split(b,y,".");for(i=1;i<=3;i++) if(x[i]+0<y[i]+0){print -1;exit} else if(x[i]+0>y[i]+0){print 1;exit} print 0}')" -lt 0 ]; then
            newest=$name; newest_version=$version
        fi
    done
    if [ -n "$newest" ] && [ -f "$ROOT/MiSTer_gui" ] && [ -f "$ROOT/mister-gui" ]; then
        [ ! -L "$ROOT/MiSTer_gui" ] && [ ! -L "$ROOT/mister-gui" ] ||
            fail 'versioned installation has unsafe bootstrap files'
        if [ -e "$LINK" ] || [ -L "$LINK" ]; then
            active_target || fail "invalid version pin: $LINK"
        fi
        ROUTINE=1
    fi
fi
command -v curl >/dev/null 2>&1 || fail 'curl is required for verified HTTPS'
command -v df >/dev/null 2>&1 || fail 'df is required'
CA_BUNDLE=
for path in /media/fat/Scripts/.config/downloader/cacert.pem "$ROOT/cacert.pem" /etc/ssl/certs/cacert.pem /etc/ssl/cert.pem; do
    if [ -f "$path" ] && [ -r "$path" ]; then CA_BUNDLE=$path; break; fi
done
curl_https() {
    if [ -n "$CA_BUNDLE" ]; then curl --cacert "$CA_BUNDLE" "$@"
    else curl "$@"; fi
}
progress_run() {
    progress_hint=$1; shift
    if [ ! -t 1 ]; then
        printf '  %s\n' "$progress_hint"
        "$@"
        return $?
    fi
    "$@" &
    progress_pid=$!
    progress_frame=0
    while kill -0 "$progress_pid" 2>/dev/null; do
        case $((progress_frame % 4)) in
            0) progress_spinner='|' ;;
            1) progress_spinner='/' ;;
            2) progress_spinner='-' ;;
            3) progress_spinner='\' ;;
        esac
        printf '\r\033[2K  %s %s' "$progress_spinner" "$progress_hint"
        progress_frame=$((progress_frame+1))
        sleep 0.4
    done
    if wait "$progress_pid"; then
        printf '\r\033[2K  [OK] %s\n' "$progress_hint"
        return 0
    else
        progress_status=$?
        printf '\r\033[2K'
        return "$progress_status"
    fi
}
STAGE=$(mktemp -d "$ROOT/.update-staging/run-XXXXXX") || fail 'cannot create staging'
fetch() {
    fetch_url=$1; fetch_out=$2; fetch_limit=$3; fetch_timeout=$4
    case "$fetch_url" in https://*) :;; *) fail "non-HTTPS URL: $fetch_url";; esac
    fetch_name=${fetch_url##*/}
    if [ "$fetch_url" = "$API" ]; then fetch_hint='Checking GitHub for the latest GUI release'
    else fetch_hint="Downloading $fetch_name"; fi
    fetch_attempt=0
    while [ "$fetch_attempt" -lt 2 ]; do
        rm -f "$fetch_out"
        if progress_run "$fetch_hint" curl_https --proto '=https' --proto-redir '=https' --fail --location --max-redirs 5 \
            --silent --show-error --connect-timeout 12 --max-time "$fetch_timeout" \
            --max-filesize "$fetch_limit" --output "$fetch_out" --url "$fetch_url"; then
            fetch_size=$(wc -c < "$fetch_out")
            [ "$fetch_size" -gt 0 ] && [ "$fetch_size" -le "$fetch_limit" ] || fail "invalid download size: $fetch_out"
            return
        else
            fetch_code=$?
        fi
        case "$fetch_code" in 1|2|22|35|60|63|77) break;; esac
        fetch_attempt=$((fetch_attempt+1))
    done
    fail "verified HTTPS download failed: $fetch_url (check CA bundle and curl options)"
}
# The MiSTer Main (MiSTer_gui) of the release: since 0.9.1 every run brings the newest one, whatever library is installed. It boots the
# MiSTer, so it is checked like tools/dev/package-release.sh checks it: SHA-256 from SHA256SUMS, 32-bit ARM hard-float ELF, a plausible size
# and the loader-error string of the GUI patch. The old file stays as MiSTer_gui.previous; the new one goes in with one rename.
arm_hardfloat() {
    [ "$(od -An -tx1 -j4 -N2 "$1" | tr -d ' \n')" = 0101 ] || return 1
    [ "$(od -An -tx1 -j18 -N2 "$1" | tr -d ' \n')" = 2800 ] || return 1
    flags=$(od -An -tx1 -j36 -N4 "$1" | tr -d ' \n')
    [ "${#flags}" -eq 8 ] || return 1
    [ $((0x$(printf %s "$flags" | cut -c3-4) & 4)) -ne 0 ]
}
sync_main() {
    main_expected=$(awk '$2=="MiSTer_gui" {print $1}' "$STAGE/SHA256SUMS")
    [ "${#main_expected}" -eq 64 ] || fail 'SHA256SUMS has no MiSTer_gui entry'
    [ ! -L "$ROOT/MiSTer_gui" ] || fail 'MiSTer_gui is a symbolic link'
    if [ -f "$ROOT/MiSTer_gui" ] && [ "$(sha "$ROOT/MiSTer_gui")" = "$main_expected" ]; then
        echo 'MiSTer Main is up to date.'
        return 0
    fi
    free_kb=$(df -Pk "$ROOT" | awk 'NR==2 {print $4}')
    [ "$free_kb" -ge 32768 ] || fail 'not enough free space for MiSTer Main'
    fetch "$url/MiSTer_gui" "$STAGE/MiSTer_gui" 16777216 120
    elf "$STAGE/MiSTer_gui" || fail 'MiSTer_gui is not an ELF file'
    progress_run 'Verifying SHA-256 for MiSTer_gui' verify_sha "$STAGE/MiSTer_gui" "$main_expected" || fail 'hash mismatch: MiSTer_gui'
    arm_hardfloat "$STAGE/MiSTer_gui" || fail 'MiSTer_gui is not a 32-bit ARM hard-float program'
    main_size=$(wc -c < "$STAGE/MiSTer_gui")
    { [ "$main_size" -ge 1048576 ] && [ "$main_size" -le 16777216 ]; } || fail 'MiSTer_gui has an unexpected size'
    grep -aFq '/media/fat/mister-pat/logs/loader.log' "$STAGE/MiSTer_gui" || fail 'MiSTer_gui lacks the loader error handling'
    copy_checked "$STAGE/MiSTer_gui" "$ROOT/MiSTer_gui.new-$$" "$main_expected"
    if [ -f "$ROOT/MiSTer_gui" ]; then
        cp "$ROOT/MiSTer_gui" "$ROOT/MiSTer_gui.previous.new-$$" || fail 'cannot keep the previous MiSTer_gui'
        mv -f "$ROOT/MiSTer_gui.previous.new-$$" "$ROOT/MiSTer_gui.previous" || fail 'cannot keep the previous MiSTer_gui'
    fi
    mv -f "$ROOT/MiSTer_gui.new-$$" "$ROOT/MiSTer_gui" || fail 'cannot install MiSTer_gui'
    sync
    echo 'MiSTer Main updated. Restart MiSTer to use it.'
}
# A recursive awk tokenizer reads only top-level release fields and assets[].name.
cat > "$STAGE/release-json.awk" <<'AWK'
function bad() { exit 2 }
function ws() { while (p<=length(s) && substr(s,p,1) ~ /[ \t\r\n]/) p++ }
function string( c,e,h,n,i) {
    ws(); if (substr(s,p,1)!="\"") bad(); p++; val=""
    while(p<=length(s)) {
        c=substr(s,p++,1)
        if(c=="\"") return val
        if(c=="\\") {
            e=substr(s,p++,1)
            if(e=="u") {
                h=substr(s,p,4); if(h !~ /^[0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F]$/) bad()
                p+=4; n=0; for(i=1;i<=4;i++) { c=index("0123456789abcdef",tolower(substr(h,i,1)))-1; n=n*16+c }
                c=n<128?sprintf("%c",n):"?"
            } else if(e=="\"" || e=="\\" || e=="/") c=e
            else if(e=="n") c="\n"; else if(e=="r") c="\r"; else if(e=="t") c="\t"
            else if(e=="b" || e=="f") c="?"; else bad()
        } else if(c ~ /[[:cntrl:]]/) bad()
        val=val c
    }
    bad()
}
function value(depth,context, c,key,v,t,subcontext,count,start) {
    if(depth>32) bad(); ws(); c=substr(s,p,1)
    if(c=="{") {
        p++; ws(); count=0
        if(substr(s,p,1)!="}") while(1) {
            key=string(); ws(); if(substr(s,p++,1)!=":") bad()
            subcontext=context=="root"?key:(context=="asset"?"asset-field":"ignore")
            value(depth+1,subcontext); v=val; t=typ
            if(context=="root" && (key=="tag_name" || key=="draft" || key=="prerelease" || key=="body" || key=="assets")) {
                if(++seen[key]!=1) bad(); if(key=="tag_name" && t!="string") bad()
                if((key=="draft" || key=="prerelease") && t!="bool") bad()
                if(key=="body" && t!="string") bad(); if(key=="assets" && t!="array") bad()
                if(key=="tag_name") tag=v; if(key=="draft" || key=="prerelease") flags[key]=v
            }
            if(context=="asset" && key=="name") {if(++count!=1 || t!="string" || ++names[v]!=1) bad(); print "asset=" v}
            ws(); c=substr(s,p++,1); if(c=="}") break; if(c!=",") bad()
        }
        else p++
        if(context=="asset" && count!=1) bad(); typ="object"; val=""; return
    }
    if(c=="[") {
        p++; ws(); if(substr(s,p,1)!="]") while(1) {
            value(depth+1,context=="assets"?"asset":"ignore"); ws(); c=substr(s,p++,1)
            if(c=="]") break; if(c!=",") bad()
        }
        else p++
        typ="array"; val=""; return
    }
    if(c=="\"") {val=string(); typ="string"; return}
    if(substr(s,p,4)=="true") {p+=4; val="true"; typ="bool"; return}
    if(substr(s,p,5)=="false") {p+=5; val="false"; typ="bool"; return}
    if(substr(s,p,4)=="null") {p+=4; val=""; typ="null"; return}
    if(c ~ /[-0-9]/) {
        if(c=="-") p++
        c=substr(s,p,1)
        if(c=="0") p++
        else {
            if(c !~ /[1-9]/) bad()
            while(substr(s,p,1) ~ /[0-9]/) p++
        }
        if(substr(s,p,1)==".") {
            p++; start=p; while(substr(s,p,1) ~ /[0-9]/) p++; if(p==start) bad()
        }
        c=substr(s,p,1)
        if(c=="e" || c=="E") {
            p++; c=substr(s,p,1); if(c=="+" || c=="-") p++
            start=p; while(substr(s,p,1) ~ /[0-9]/) p++; if(p==start) bad()
        }
        val=""; typ="number"; return
    }
    bad()
}
{ s=s $0 "\n" }
END {
    p=1; value(0,"root"); ws(); if(p<=length(s)) bad()
    if(seen["tag_name"]!=1 || seen["draft"]!=1 || seen["prerelease"]!=1 || seen["body"]!=1 || seen["assets"]!=1) bad()
    if(flags["draft"]!="false" || flags["prerelease"]!="false") bad()
    print "tag=" tag
}
AWK
fetch "$API" "$STAGE/release.json" 1048576 15
awk -f "$STAGE/release-json.awk" "$STAGE/release.json" > "$STAGE/fields" || fail 'invalid GitHub release JSON'
TAG=$(sed -n 's/^tag=//p' "$STAGE/fields")
case "$TAG" in v*) VERSION=${TAG#v};; *) fail 'release tag must be vX.Y.Z';; esac
valid_version "$VERSION" || fail 'invalid release version'
LIB="mister-pats-gui-$VERSION.so"
if [ "$ROUTINE" -eq 1 ]; then
    selected_version=$newest_version
    if [ -L "$LINK" ]; then
        active_target || fail "invalid version pin: $LINK"
        selected_version=$active_version
    fi
    relation=$(awk -v a="$selected_version" -v b="$VERSION" 'BEGIN {split(a,x,".");split(b,y,".");for(i=1;i<=3;i++) if(x[i]+0<y[i]+0){print -1;exit} else if(x[i]+0>y[i]+0){print 1;exit} print 0}')
    if [ "$relation" -ge 0 ]; then
        # No newer library, but the MiSTer Main of the newest release is still brought along (see sync_main).
        LIB_NEWER=0
        required_assets="MiSTer_gui release-info.txt SHA256SUMS"
    else
        LIB_NEWER=1
        required_assets="$LIB MiSTer_gui disc-index.tsv DISC-INDEX-SOURCE.txt disc-index.sha256 release-info.txt SHA256SUMS"
    fi
else
    required_assets="mister-gui MiSTer_gui $LIB disc-index.tsv DISC-INDEX-SOURCE.txt disc-index.sha256 release-info.txt SHA256SUMS"
fi
for name in $required_assets; do
    grep -Fx "asset=$name" "$STAGE/fields" >/dev/null || fail "missing release asset $name"
done
url="$BASE/$TAG"
fetch "$url/release-info.txt" "$STAGE/release-info.txt" 1024 15
fetch "$url/SHA256SUMS" "$STAGE/SHA256SUMS" 4096 15
[ "$(wc -l < "$STAGE/release-info.txt")" -eq 3 ] ||
    [ "$(wc -l < "$STAGE/release-info.txt")" -eq 5 ] || fail 'invalid release-info.txt'
[ "$(tail -c 1 "$STAGE/release-info.txt" | od -An -tu1 | tr -d ' \n')" = 10 ] || fail 'release-info.txt must end in LF'
awk -v v="$VERSION" 'NR==1 && $0!="version="v {exit 1} NR==2 && $0!="loader_abi=1" {exit 1} NR==3 && $0 !~ /^gamesdb_format=(0|[1-9][0-9]*)$/ {exit 1} NR==4 && (substr($0,1,21)!="backup_script_sha256=" || length(substr($0,22))!=64 || substr($0,22) ~ /[^0-9a-f]/) {exit 1} NR==5 && (substr($0,1,22)!="restore_script_sha256=" || length(substr($0,23))!=64 || substr($0,23) ~ /[^0-9a-f]/) {exit 1} NR>5 {exit 1} END {if(NR!=3 && NR!=5) exit 1}' "$STAGE/release-info.txt" || fail 'invalid release-info.txt fields'
format=$(sed -n '3s/^gamesdb_format=//p' "$STAGE/release-info.txt")
BACKUP_HASH=$(sed -n '4s/^backup_script_sha256=//p' "$STAGE/release-info.txt")
RESTORE_HASH=$(sed -n '5s/^restore_script_sha256=//p' "$STAGE/release-info.txt")
case "$format" in ''|*[!0-9]*) fail 'invalid gamesdb format';; esac
[ "$format" = 0 ] || case "$format" in 0*) fail 'leading zero in gamesdb format';; esac
[ "$format" -le 65535 ] || fail 'invalid gamesdb format'
[ "$(wc -l < "$STAGE/SHA256SUMS")" -eq 4 ] || fail 'invalid SHA256SUMS line count'
awk -v lib="$LIB" 'BEGIN {names[1]="mister-gui";names[2]="MiSTer_gui";names[3]=lib;names[4]="release-info.txt"} {if(length($0)!=66+length(names[NR]) || substr($0,65,2)!="  " || substr($0,67)!=names[NR] || substr($0,1,64) ~ /[^0-9a-f]/) exit 1} END {if(NR!=4) exit 1}' "$STAGE/SHA256SUMS" || fail 'invalid SHA256SUMS format'
expected=$(awk '$2=="release-info.txt" {print $1}' "$STAGE/SHA256SUMS")
[ "$(sha "$STAGE/release-info.txt")" = "$expected" ] || fail 'release-info hash mismatch'
if [ "$ROUTINE" -eq 1 ] && [ "${LIB_NEWER:-1}" -eq 0 ]; then
    sync_main
    echo "No newer library (selected v$selected_version; GitHub v$VERSION)."
    exit 0
fi
fetch "$url/disc-index.sha256" "$STAGE/disc-index.sha256" 256 15
awk 'BEGIN {names[1]="disc-index.tsv";names[2]="DISC-INDEX-SOURCE.txt"} {if(length($0)!=66+length(names[NR]) || substr($0,65,2)!="  " || substr($0,67)!=names[NR] || substr($0,1,64) ~ /[^0-9a-f]/) exit 1} END {if(NR!=2) exit 1}' "$STAGE/disc-index.sha256" || fail 'invalid disc-index.sha256'
fetch "$url/disc-index.tsv" "$STAGE/disc-index.tsv" 2097152 30
expected=$(awk '$2=="disc-index.tsv" {print $1}' "$STAGE/disc-index.sha256")
[ "$(sha "$STAGE/disc-index.tsv")" = "$expected" ] || fail 'disc-index hash mismatch'
fetch "$url/DISC-INDEX-SOURCE.txt" "$STAGE/DISC-INDEX-SOURCE.txt" 16384 15
expected=$(awk '$2=="DISC-INDEX-SOURCE.txt" {print $1}' "$STAGE/disc-index.sha256")
[ "$(sha "$STAGE/DISC-INDEX-SOURCE.txt")" = "$expected" ] || fail 'disc-index attribution hash mismatch'
awk -F '\t' 'NR==1 && $0 !~ /^#/ && NF!=3 {exit 1} $0 !~ /^#/ && (NF!=3 || ($1!="PSX" && $1!="SATURN") || $2=="" || $3=="") {exit 1} END {if(NR<2) exit 1}' "$STAGE/disc-index.tsv" || fail 'invalid disc-index.tsv'
if [ -n "$BACKUP_HASH" ] && [ -n "$RESTORE_HASH" ]; then
    fetch "https://raw.githubusercontent.com/pat-east/mister-pats-gui/$TAG/tools/backup-mister-pat.sh" "$STAGE/backup-mister-pat.sh" 16384 15
    fetch "https://raw.githubusercontent.com/pat-east/mister-pats-gui/$TAG/tools/restore-mister-pat.sh" "$STAGE/restore-mister-pat.sh" 16384 15
    [ "$(sha "$STAGE/backup-mister-pat.sh")" = "$BACKUP_HASH" ] || fail 'backup script hash mismatch'
    [ "$(sha "$STAGE/restore-mister-pat.sh")" = "$RESTORE_HASH" ] || fail 'restore script hash mismatch'
    head -n 1 "$STAGE/backup-mister-pat.sh" | grep -Fx '#!/bin/sh' >/dev/null || fail 'invalid backup script'
    head -n 1 "$STAGE/restore-mister-pat.sh" | grep -Fx '#!/bin/sh' >/dev/null || fail 'invalid restore script'
fi
install_disc_assets() {
    index_hash=$(awk '$2=="disc-index.tsv" {print $1}' "$STAGE/disc-index.sha256")
    source_hash=$(awk '$2=="DISC-INDEX-SOURCE.txt" {print $1}' "$STAGE/disc-index.sha256")
    copy_checked "$STAGE/disc-index.tsv" "$ROOT/disc-index.tsv.new-$$" "$index_hash"
    mv -f "$ROOT/disc-index.tsv.new-$$" "$ROOT/disc-index.tsv" || fail 'cannot install disc index'
    copy_checked "$STAGE/DISC-INDEX-SOURCE.txt" "$ROOT/DISC-INDEX-SOURCE.txt.new-$$" "$source_hash"
    mv -f "$ROOT/DISC-INDEX-SOURCE.txt.new-$$" "$ROOT/DISC-INDEX-SOURCE.txt" || fail 'cannot install disc index attribution'
    if [ -n "$BACKUP_HASH" ] && [ -n "$RESTORE_HASH" ]; then
        mkdir -p "$ROOT/tools" || fail 'cannot create tools folder'
        [ -d "$ROOT/tools" ] && [ ! -L "$ROOT/tools" ] || fail 'unsafe tools folder'
        for script in backup-mister-pat.sh restore-mister-pat.sh; do
            cp "$STAGE/$script" "$ROOT/tools/.$script.new-$$" || fail "cannot stage $script"
            chmod 755 "$ROOT/tools/.$script.new-$$" || fail "cannot chmod $script"
            [ "$(sha "$ROOT/tools/.$script.new-$$")" = "$(sha "$STAGE/$script")" ] || fail "copy hash mismatch: $script"
            mv -f "$ROOT/tools/.$script.new-$$" "$ROOT/tools/$script" || fail "cannot install $script"
        done
    fi
}
if [ "$ROUTINE" -eq 1 ]; then
    fetch "$url/$LIB" "$STAGE/$LIB" 67108864 120
    elf "$STAGE/$LIB" || fail "not an ELF file: $LIB"
    expected=$(awk -v n="$LIB" '$2==n {print $1}' "$STAGE/SHA256SUMS")
    progress_run "Verifying SHA-256 for $LIB" verify_sha "$STAGE/$LIB" "$expected" || fail "hash mismatch: $LIB"
    destination="$ROOT/$LIB"
    if [ -e "$destination" ] || [ -L "$destination" ]; then
        [ -f "$destination" ] && [ ! -L "$destination" ] &&
            [ "$(sha "$destination")" = "$expected" ] || fail "versioned library differs: $destination"
        install_disc_assets
        echo "v$VERSION already installed; disc index refreshed."
        sync_main
        exit 0
    fi
    free_kb=$(df -Pk "$ROOT" | awk 'NR==2 {print $4}')
    needed_kb=$(du -sk "$STAGE/$LIB" | awk '{print $1}')
    [ "$free_kb" -ge $((needed_kb+1024)) ] || fail 'not enough free space'
    copy_checked "$STAGE/$LIB" "$destination.new-$$" "$expected"
    mv "$destination.new-$$" "$destination" || fail "cannot install $destination"
    install_disc_assets
    sync
    sync_main
    if [ -L "$LINK" ]; then
        echo "v$VERSION installed. Version pin $(readlink "$LINK") remains active."
    elif [ "${MISTER_PAT_FIRST_INSTALL:-0}" = 1 ]; then
        echo "[GUI] v$VERSION installed; returning to first-time setup."
    else
        echo "v$VERSION installed. Restart MiSTer to load the newest library."
    fi
    exit 0
fi
if active_target; then
    old=$target; current=$active_version
    [ "$MODE" != --migrate-legacy ] || fail 'migration requested but a versioned GUI is already active'
    for name in mister-gui MiSTer_gui; do
        [ -f "$ROOT/$name" ] && [ ! -L "$ROOT/$name" ] || fail "installed binary needs repair: $ROOT/$name"
    done
else
    [ ! -e "$ROOT/mister-pats-gui.so" ] && [ ! -L "$ROOT/mister-pats-gui.so" ] || fail 'broken active link; repair manually'
    old=
    current=
    partial=0
    if [ -e "$ROOT/mister-gui" ] || [ -e "$ROOT/MiSTer_gui" ]; then
        if [ "$MODE" = --migrate-legacy ] && [ -f "$ROOT/mister-gui" ] && [ -f "$ROOT/MiSTer_gui" ]; then
            old=legacy
        elif [ "$MODE" = install ] && [ -f "$ROOT/$LIB" ] && [ ! -L "$ROOT/$LIB" ]; then
            partial=1
        else
            fail 'unknown installation; use --migrate-legacy only for a verified legacy GUI'
        fi
    else
        [ "$MODE" = install ] || fail 'no legacy installation to migrate'
    fi
fi
if [ -n "$current" ]; then
    relation=$(awk -v a="$current" -v b="$VERSION" 'BEGIN {split(a,x,".");split(b,y,".");for(i=1;i<=3;i++) if(x[i]+0<y[i]+0){print -1;exit} else if(x[i]+0>y[i]+0){print 1;exit} print 0}')
    [ "$relation" -le 0 ] || fail "installed v$current is newer than v$VERSION"
fi
printf 'Installed: %s; selected: v%s\n' "${current:-${old:-none}}" "$VERSION"
for name in mister-gui MiSTer_gui "$LIB"; do
    fetch "$url/$name" "$STAGE/$name" 67108864 120
    elf "$STAGE/$name" || fail "not an ELF file: $name"
    expected=$(awk -v n="$name" '$2==n {print $1}' "$STAGE/SHA256SUMS")
    progress_run "Verifying SHA-256 for $name" verify_sha "$STAGE/$name" "$expected" || fail "hash mismatch: $name"
done
if [ "${partial:-0}" -eq 1 ]; then
    for name in mister-gui MiSTer_gui "$LIB"; do
        expected=$(awk -v n="$name" '$2==n {print $1}' "$STAGE/SHA256SUMS")
        if [ -e "$ROOT/$name" ] || [ -L "$ROOT/$name" ]; then
            [ -f "$ROOT/$name" ] && [ ! -L "$ROOT/$name" ] && [ "$(sha "$ROOT/$name")" = "$expected" ] || fail "unlinked installation differs from release: $ROOT/$name"
        elif [ "$name" = "$LIB" ]; then
            fail "missing partial-install library: $ROOT/$LIB"
        fi
    done
    for name in MiSTer_gui mister-gui; do
        [ -e "$ROOT/$name" ] && continue
        expected=$(awk -v n="$name" '$2==n {print $1}' "$STAGE/SHA256SUMS")
        copy_checked "$STAGE/$name" "$ROOT/$name.new-$$" "$expected"
        mv -f "$ROOT/$name.new-$$" "$ROOT/$name" || fail "cannot complete interrupted first installation: $name"
    done
    install_disc_assets
    sync
    if [ "${MISTER_PAT_FIRST_INSTALL:-0}" = 1 ]; then
        echo "[GUI] v$VERSION installed; returning to first-time setup."
    else
        echo "v$VERSION installed. Restart MiSTer to load the newest library."
    fi
    exit 0
fi
if [ "${relation:--1}" -eq 0 ]; then
    for name in mister-gui MiSTer_gui "$LIB"; do
        expected=$(awk -v n="$name" '$2==n {print $1}' "$STAGE/SHA256SUMS")
        [ -f "$ROOT/$name" ] && [ ! -L "$ROOT/$name" ] && [ "$(sha "$ROOT/$name")" = "$expected" ] || fail "installed v$VERSION differs: $name"
    done
    install_disc_assets
    echo 'Already up to date.'
    exit 0
fi
# Leave room for new binaries and same-volume staging copies.
free_kb=$(df -Pk "$ROOT" | awk 'NR==2 {print $4}')
needed_kb=$(du -sk "$STAGE" | awk '{print $1}')
[ "$free_kb" -ge $((needed_kb*2+1024)) ] || fail 'not enough free space'
newlib="$ROOT/$LIB"
expected=$(awk -v n="$LIB" '$2==n {print $1}' "$STAGE/SHA256SUMS")
if [ -e "$newlib" ] || [ -L "$newlib" ]; then
    [ -f "$newlib" ] && [ ! -L "$newlib" ] && [ "$(sha "$newlib")" = "$expected" ] || fail "versioned library differs: $newlib"
else
    copy_checked "$STAGE/$LIB" "$newlib.new-$$" "$expected"
    mv "$newlib.new-$$" "$newlib" || fail "cannot install $newlib"
fi
for name in MiSTer_gui mister-gui; do
    expected=$(awk -v n="$name" '$2==n {print $1}' "$STAGE/SHA256SUMS")
    if ! cp "$STAGE/$name" "$ROOT/$name.new-$$" || ! chmod 755 "$ROOT/$name.new-$$" || [ "$(sha "$ROOT/$name.new-$$")" != "$expected" ] || ! mv -f "$ROOT/$name.new-$$" "$ROOT/$name"; then
        fail "commit failed at $name"
    fi
done
install_disc_assets
sync
sync
echo "[GUI] Main GUI files are ready. Checking and downloading optional interface assets..."
# Optional assets run only after the release has committed.
ICON_COMMIT=2fcc05a0695326e25451d1e66c8db08f4d20e928
FONT_VERSION=2.0.0
if progress_run 'Checking available system icons' curl_https --proto '=https' --proto-redir '=https' --fail --location --silent --show-error --connect-timeout 12 --max-time 15 --max-filesize 1048576 \
    "https://api.github.com/repos/pat-east/mister-pats-gui/contents/assets/icons?ref=$ICON_COMMIT" -o "$STAGE/icons.json"; then
    sed -n 's/^[[:space:]]*"name":[[:space:]]*"\([A-Za-z0-9._-]*\.bmp\)".*/\1/p' "$STAGE/icons.json" > "$STAGE/icons.txt"
    while IFS= read -r name; do
        [ -n "$name" ] || continue
        if [ -s "$ROOT/icons/$name" ] && [ "$(od -An -tx1 -N2 "$ROOT/icons/$name" | tr -d ' \n')" = 424d ]; then continue; fi
        if progress_run "Downloading system icon $name" curl_https --proto '=https' --proto-redir '=https' --fail --location --silent --show-error --connect-timeout 12 --max-time 15 --max-filesize 1048576 \
            "https://raw.githubusercontent.com/pat-east/mister-pats-gui/$ICON_COMMIT/assets/icons/$name" -o "$STAGE/$name" && \
            [ "$(od -An -tx1 -N2 "$STAGE/$name" | tr -d ' \n')" = 424d ]; then
            cp "$STAGE/$name" "$ROOT/icons/$name.new-$$" && mv "$ROOT/icons/$name.new-$$" "$ROOT/icons/$name" || echo "[WARN] Could not install system icon $name." >&2
        else echo "[WARN] Could not download system icon $name." >&2; fi
    done < "$STAGE/icons.txt"
else echo '[WARN] System icons are unavailable; continuing without them.' >&2; fi
tabiconbase="https://raw.githubusercontent.com/pat-east/mister-pats-gui/v$VERSION/assets/tab-icons"
tab_icon_valid() {
    [ -s "$1" ] && [ "$(od -An -tx1 -N2 "$1" | tr -d ' \n')" = 424d ] && \
        [ "$(od -An -tx1 -j18 -N4 "$1" | tr -d ' \n')" = 1a000000 ] && \
        [ "$(od -An -tx1 -j22 -N4 "$1" | tr -d ' \n')" = 1a000000 ] && \
        [ "$(od -An -tx1 -j28 -N2 "$1" | tr -d ' \n')" = 1800 ] && \
        [ "$(od -An -tx1 -j30 -N4 "$1" | tr -d ' \n')" = 00000000 ]
}
if progress_run 'Checking available tab icons' curl_https --proto '=https' --proto-redir '=https' --fail --location --silent --show-error --connect-timeout 12 --max-time 15 --max-filesize 65536 \
    "$tabiconbase/manifest.tsv" -o "$STAGE/tab-icons.tsv"; then
    awk -F '\t' 'NF >= 2 && $1 ~ /^[a-z0-9-]+\.bmp$/ {print $1}' "$STAGE/tab-icons.tsv" > "$STAGE/tab-icons.txt"
    while IFS= read -r name; do
        [ -n "$name" ] || continue
        if tab_icon_valid "$ROOT/tab-icons/$name"; then continue; fi
        if progress_run "Downloading tab icon $name" curl_https --proto '=https' --proto-redir '=https' --fail --location --silent --show-error --connect-timeout 12 --max-time 15 --max-filesize 1048576 \
            "$tabiconbase/$name" -o "$STAGE/$name" && \
            tab_icon_valid "$STAGE/$name"; then
            cp "$STAGE/$name" "$ROOT/tab-icons/$name.new-$$" && mv "$ROOT/tab-icons/$name.new-$$" "$ROOT/tab-icons/$name" || echo "[WARN] Could not install tab icon $name." >&2
        else echo "[WARN] Could not download tab icon $name." >&2; fi
    done < "$STAGE/tab-icons.txt"
else echo '[WARN] Tab icons are unavailable; continuing without them.' >&2; fi
fontbase="https://raw.githubusercontent.com/floriankarsten/space-grotesk/$FONT_VERSION"
for name in SpaceGrotesk-Bold.ttf SpaceGrotesk-Medium.ttf; do
    if progress_run "Downloading font $name" curl_https --proto '=https' --proto-redir '=https' --fail --location --silent --show-error --connect-timeout 12 --max-time 15 --max-filesize 10485760 \
        "$fontbase/fonts/ttf/static/$name" -o "$STAGE/$name" && \
        [ "$(od -An -tx1 -N4 "$STAGE/$name" | tr -d ' \n')" = 00010000 ]; then
        cp "$STAGE/$name" "$ROOT/fonts/$name.new-$$" && mv "$ROOT/fonts/$name.new-$$" "$ROOT/fonts/$name" || echo "[WARN] Could not install font $name." >&2
    else echo "[WARN] Could not download or validate font $name." >&2; fi
done
if progress_run 'Downloading font license' curl_https --proto '=https' --proto-redir '=https' --fail --location --silent --show-error --connect-timeout 12 --max-time 15 --max-filesize 1048576 \
    "$fontbase/OFL.txt" -o "$STAGE/OFL.txt" && [ -s "$STAGE/OFL.txt" ]; then
    cp "$STAGE/OFL.txt" "$ROOT/fonts/SpaceGrotesk-OFL.txt.new-$$" && mv "$ROOT/fonts/SpaceGrotesk-OFL.txt.new-$$" "$ROOT/fonts/SpaceGrotesk-OFL.txt" || echo '[WARN] Could not install font license.' >&2
else echo '[WARN] Could not download the font license.' >&2; fi
if [ "${MISTER_PAT_FIRST_INSTALL:-0}" = 1 ]; then
    echo '[GUI] GUI files and optional assets are ready. Returning to setup...'
    exit 0
fi
INI=/media/fat/MiSTer.ini
if [ -r "$INI" ]; then
    [ "$(ini_value main)" = 'mister-pat/MiSTer_gui' ] || echo "Add to [MiSTer] in $INI: main=mister-pat/MiSTer_gui"
    [ "$(ini_value gui)" = 'mister-pat/mister-gui' ] || echo "Add to [MiSTer] in $INI: gui=mister-pat/mister-gui"
else
    printf 'Add to [MiSTer] in %s:\nmain=mister-pat/MiSTer_gui\ngui=mister-pat/mister-gui\n' "$INI"
fi
