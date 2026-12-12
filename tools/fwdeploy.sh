#!/bin/bash
# Ships Waggle to the projects that use it.
#
# The library is three files: fw.inc (protocol), io.inc (input hygiene,
# fw.inc loads it from next to itself) and fw.js (client). Nothing else
# is ever copied — the api/ skeleton is taken by hand once when a project
# is born, and the demos (examples/basic_demo) are not copied at all.
#
# Why copy and not symlink: fw.inc is a file whose bug means the project
# does not run at all. With a symlink a change would hit all projects at
# once and they could not be deployed one by one. With a copy each project
# carries its own file, its git shows "Waggle at 1.0.0" and deploying is
# a deliberate step.
#
#   ./tools/fwdeploy.sh --check              status of all targets
#   ./tools/fwdeploy.sh <path>...            ship from this tree (asks)
#   ./tools/fwdeploy.sh -y <path>...         ship without asking
#   ./tools/fwdeploy.sh --from v1.0.0 …      ship from a release on GitHub
#   ./tools/fwdeploy.sh --from main --check  what would come from the main branch
#
# Without --from this tree is used, so the script works without network
# and without login. With --from the files are downloaded from the given
# tag or branch — that way you can ship to a server that has no working
# copy of Waggle.
#
# The target is the project root. The script finds where things belong:
#   fw.inc  ->  lib/fw.inc, api/fw.inc, bff/fw.inc or fw.inc
#   io.inc  ->  the same, plus _core/io.inc (data API with modules, glitcher)
#   fw.js   ->  fw.js, app/fw.js or public/fw.js
# It never creates anything that is not there yet — otherwise a typo in
# a path would create a new file instead of a message.
#
# Without paths the list from tools/targets.local is used (one path per
# line, # is a comment). That file is outside git, it is a local matter.

set -u
REPO="${WAGGLE_REPO:-shimmi2/waggle}"
HOME_DIR="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$HOME_DIR"
YES=0; CHECK=0; REF=''; TMP=''; TARGETS=()

while [ $# -gt 0 ]; do
    case "$1" in
        -y|--yes)   YES=1 ;;
        --check)    CHECK=1 ;;
        --from)     shift; REF="${1:-}"; [ -n "$REF" ] || { echo "--from needs a tag or branch" >&2; exit 2; } ;;
        --repo)     shift; REPO="${1:-}" ;;
        -h|--help)  sed -n '2,34p' "$0"; exit 0 ;;
        -*)         echo "unknown option $1" >&2; exit 2 ;;
        *)          TARGETS+=("$1") ;;
    esac
    shift
done

cleanup() { [ -n "$TMP" ] && rm -rf "$TMP"; }
trap cleanup EXIT

# Optional files (AI, Czech). Shipped only where they already are — a
# project that does not have them does not want them. The path is the
# one in the source; in the project they are found by name.
OPTIONAL="fw-agent.js fw-chat.js fw-texts.js fw-chat.inc fw-texts.inc mcp/fw-mcp.inc"

release_of() {   # extracts the release number from a file, .inc or .js
    local v
    v="$(grep -om1 "RELEASE[^0-9]*['\"]\([0-9.]*\)" "$1" 2>/dev/null \
        | grep -o "[0-9][0-9.]*" | tail -1)"
    echo "${v:-no version}"
}

# --- downloading a release from GitHub --------------------------------
# gh can read a private repo, curl only a public one. Tried in that order.
download() {
    local ref="$1" f dir
    dir="$(mktemp -d)" || return 1
    mkdir -p "$dir/mcp"
    for f in io.inc fw.inc fw.js $OPTIONAL; do
        if command -v gh >/dev/null 2>&1 && \
           gh api "repos/$REPO/contents/$f?ref=$ref" \
              -H "Accept: application/vnd.github.raw" > "$dir/$f" 2>/dev/null \
           && [ -s "$dir/$f" ]; then
            :
        elif command -v curl >/dev/null 2>&1 && \
             curl -fsL "https://raw.githubusercontent.com/$REPO/$ref/$f" -o "$dir/$f" 2>/dev/null \
             && [ -s "$dir/$f" ]; then
            :
        else
            echo "could not download $f from $REPO@$ref" >&2
            echo "  (a private repo needs a logged-in gh: gh auth status)" >&2
            rm -rf "$dir"; return 1
        fi
        # A truncated or error file must not overwrite a running project.
        # Optional files carry no RELEASE; php -l and node --check below guard them.
        case " $OPTIONAL " in *" $f "*) continue ;; esac
        if [ "$(release_of "$dir/$f")" = "no version" ]; then
            echo "downloaded $f does not look like Waggle (no RELEASE) — stopping" >&2
            rm -rf "$dir"; return 1
        fi
    done
    echo "$dir"
}

if [ -n "$REF" ]; then
    TMP="$(download "$REF")" || exit 1
    SRC="$TMP"
fi

if [ ${#TARGETS[@]} -eq 0 ]; then
    L="$HOME_DIR/tools/targets.local"
    if [ ! -f "$L" ]; then
        echo "nothing to ship: $L is missing and no paths were given" >&2
        echo "create it, one project path per line" >&2
        exit 2
    fi
    while IFS= read -r r; do
        r="${r%%#*}"; r="$(echo "$r" | xargs)"
        [ -n "$r" ] && TARGETS+=("$r")
    done < "$L"
fi

V_SRC="$(release_of "$SRC/fw.inc")"
[ "$V_SRC" != "no version" ] || { echo "the source $SRC/fw.inc has no FW_RELEASE" >&2; exit 1; }

# fw.inc requires io.inc, so they must be versioned together. Drifting
# apart would mean a project where half the library is from another
# release — and that shows only in behaviour, not as an error.
V_IO="$(release_of "$SRC/io.inc")"
[ "$V_IO" = "$V_SRC" ] || {
    echo "the source drifted apart: fw.inc is $V_SRC, io.inc $V_IO" >&2; exit 1; }

# The examples in the repo carry their own copies of the library (the
# library example has io.inc twice, in bff/ and in api/inc/). They are
# synced by hand and one was once three releases behind without anyone
# noticing. Checked only when shipping from the working copy — a
# downloaded release has no examples.
if [ -z "$REF" ] && [ -d "$SRC/examples" ]; then
    while IFS= read -r k; do
        z="$SRC/$(basename "$k")"; [ -f "$z" ] || z="$SRC/mcp/$(basename "$k")"
        cmp -s "$z" "$k" || echo "  !! a copy in the examples differs from the source: ${k#$SRC/} ($(release_of "$k"), source $V_SRC)"
    done <<< "$(find "$SRC/examples" \( -name fw.inc -o -name io.inc -o -name fw.js -o -name 'fw-*.js' -o -name 'fw-*.inc' \) -not -path '*/vendor/*' 2>/dev/null)"
fi

# Level = the directory in which ONE process runs. A library file marks
# its level by lying in it; when it lives in inc/ or lib/, the level is
# one up, because the entry point is there.
level() {
    local d; d="$(dirname "$1")"
    case "$(basename "$d")" in inc|lib) dirname "$d" ;; *) echo "$d" ;; esac
}

# A new library version may bring a function the project wrote itself
# long ago. PHP dies on a double declaration with a fatal error before
# the first line of the endpoint, so not one page returns 500, everything
# does.
#
# The whole level is searched, but FOREIGN levels are skipped: a
# three-tier app has its own copy of the library in bff/ and in api/inc/
# and those two processes never meet in one include graph. Skipping the
# whole rest of the project, on the other hand, would miss a collision
# in the neighbouring directory — and exactly that broke release 1.2.2.
collision() {
    local root="$1" dst="$2" f names hit found="" mine other foreign=""
    [ "${dst##*.}" = "inc" ] || return 0
    mine="$(level "$dst")"
    while IFS= read -r other; do
        [ -n "$other" ] || continue
        local pt; pt="$(level "$other")"
        [ "$pt" = "$mine" ] || foreign="$foreign $pt"
    done <<< "$(find "$root" \( -name io.inc -o -name fw.inc \) 2>/dev/null)"

    names="$(grep -hoE '^function [a-z_]+\(' "$SRC/fw.inc" "$SRC/io.inc" 2>/dev/null \
             | sed 's/^function //; s/($//' | sort -u)"
    [ -n "$names" ] || return 0
    while IFS= read -r f; do
        [ -n "$f" ] || continue
        # An indented declaration (inside if (!function_exists(…)) {…}) can
        # collide too, and PHP function names are case-insensitive.
        hit="$(grep -rliE "^[[:space:]]*function +$f *\(" "$mine" --include='*.inc' --include='*.php' 2>/dev/null \
               | grep -vE '/(io|fw)\.inc$' | while IFS= read -r h; do
                     for c in $foreign; do case "$h" in "$c"/*) continue 2 ;; esac; done
                     echo "$h"
                 done | head -1)"
        [ -n "$hit" ] && found="$found\n        $f()  in  ${hit#$root/}"
    done <<< "$names"
    [ -z "$found" ] && return 0
    echo "      !! NAME COLLISION — deploying would break the whole API on a double declaration:"
    printf "%b\n" "$found"
    echo "         Remove the project's copy, the library has that function too."
    return 1
}

find_target() {    # find_target $1=project root, $2=file name -> print the existing target
    local root="$1" f="$2" k
    for k in "lib/$f" "api/$f" "bff/$f" "_core/$f" "$f" "app/$f" "public/$f" "mcp/$f"; do
        [ -f "$root/$k" ] && { echo "$root/$k"; return 0; }
    done
    return 1
}

if [ -n "$REF" ]; then
    echo "source: $REPO@$REF (release $V_SRC)"
else
    echo "source: $SRC (release $V_SRC)"
fi

# Syntax check of the SOURCE, once for all targets. Shipping a broken
# fw.inc means 500 on the whole project, noticed only after deployment —
# the README used to claim it was checked, and all that was checked was
# that RELEASE appears somewhere in the file. It is on line fifteen of
# three hundred, so a truncated file passed.
for f in io.inc fw.inc fw-chat.inc fw-texts.inc mcp/fw-mcp.inc; do
    if command -v php >/dev/null 2>&1; then
        php -l "$SRC/$f" >/dev/null 2>&1 || {
            echo "source $f fails php -l — shipping nothing" >&2; exit 1; }
    fi
done
if command -v node >/dev/null 2>&1; then
    for f in fw.js fw-agent.js fw-chat.js fw-texts.js; do
        node --check "$SRC/$f" >/dev/null 2>&1 || {
            echo "source $f fails node --check — shipping nothing" >&2; exit 1; }
    done
fi

# Atomic write: next to the target, then rename. cp -f overwrites in
# place, so a running request could load a half-written file.
place() {
    local src="$1" dst="$2" tmp
    tmp="$(dirname "$dst")/.fwdeploy.$$.$(basename "$dst")"
    cp -f "$src" "$tmp" || { rm -f "$tmp"; return 1; }
    chmod --reference="$dst" "$tmp" 2>/dev/null || true
    # The owner too: if the web runs as another user and the file has
    # mode 640, root:root would mean 500 on the whole project.
    chown --reference="$dst" "$tmp" 2>/dev/null || true
    mv -f "$tmp" "$dst" || { rm -f "$tmp"; return 1; }
}

FAILED=0
for root in "${TARGETS[@]}"; do
    if [ ! -d "$root" ]; then
        echo "  !! $root — directory does not exist"; FAILED=1; continue
    fi
    echo "  $root"

    # A collision in one file stops the WHOLE project. It used to skip
    # only fw.inc and ship fw.js — the project then had each half of the
    # library from a different version, which is worse than shipping
    # nothing.
    SKIP=0
    for f in io.inc fw.inc; do
        dst="$(find_target "$root" "$f")" || continue
        # Names come from both library files, so a second pass would
        # print the same. The first finding is enough.
        collision "$root" "$dst" || { SKIP=1; break; }
    done
    if [ $SKIP -eq 1 ]; then
        echo "      shipping nothing to this project while the collision lasts"
        FAILED=1; continue
    fi

    for z in io.inc fw.inc fw.js $OPTIONAL; do
        f="$(basename "$z")"
        dst="$(find_target "$root" "$f")" || {
            case " $OPTIONAL " in *" $z "*) continue ;; esac
            # io.inc is new in 1.6.0 and fw.inc REQUIRES it. If only
            # fw.inc were shipped, the project would die on the missing
            # require with the first request. So it is created next to
            # fw.inc.
            if [ "$f" = "io.inc" ] && dst_fw="$(find_target "$root" fw.inc)"; then
                dst="$(dirname "$dst_fw")/io.inc"
                echo "      ${dst#$root/} — missing, creating next to fw.inc"
                [ $CHECK -eq 1 ] && continue
                # A new file has nothing to take permissions from — it takes them from fw.inc.
                cp -p "$dst_fw" "$dst" 2>/dev/null
                place "$SRC/io.inc" "$dst" && echo "        created at $V_SRC" || FAILED=1
                continue
            fi
            echo "      $f — not in the project, skipping"; continue; }
        rel="${dst#$root/}"
        if cmp -s "$SRC/$z" "$dst"; then
            echo "      $rel — identical ($(release_of "$dst"))"
            continue
        fi
        echo "      $rel — DIFFERS (project has $(release_of "$dst"), $(diff "$SRC/$z" "$dst" | grep -c '^[<>]') lines)"
        [ $CHECK -eq 1 ] && continue
        if [ $YES -eq 0 ]; then
            read -r -p "        overwrite? [y/N] " o </dev/tty
            case "$o" in a|A|y|Y) ;; *) echo "        kept"; continue ;; esac
        fi
        place "$SRC/$z" "$dst" || { FAILED=1; continue; }
        echo "        shipped at $V_SRC"
    done
done
exit $FAILED
