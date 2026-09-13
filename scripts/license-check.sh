#!/bin/bash
# The NOTICE's "re-verify at each release", made into something that runs.
#
#   scripts/license-check.sh
#
# This plugin is GPLv2-or-later and links the LunaLux engine crates, which
# are offered as "MIT OR Apache-2.0". It takes the **MIT** arm, because the
# FSF does not consider Apache-2.0 compatible with GPLv2 (ADR 0003, amended
# 2026-09-13). That is only sound for as long as *every* crate in the linked
# closure offers an MIT — or otherwise GPLv2-compatible — arm.
#
# So this walks `lunalux-ffi`'s normal-dependency closure (the entry point
# the plugin actually links, not `lunalux-stream`, which is one layer down)
# and reads each crate's own `license` field out of the exact version in the
# registry. Anything without an MIT arm, or anything copyleft, fails the
# run — which is the point: a licence defect shipped in a binary is the one
# mistake here that cannot be fixed by a patch release.
set -u

cd "$(dirname "$0")/.."
ENGINE="${LUNALUX_ENGINE:-$PWD/../lunalux-engine}"

[ -f "$ENGINE/Cargo.toml" ] || { echo "no lunalux-engine at $ENGINE" >&2; exit 1; }

echo "Linked closure of lunalux-ffi (the plugin's only door into the engine):"
echo

FAILED=0
WORKSPACE_ROOT="$ENGINE"

cd "$ENGINE" || exit 1
cargo tree -p lunalux-ffi --edges normal --prefix none 2>/dev/null \
    | sed 's/ (\*)$//' | awk '{print $1, $2}' | sort -u \
    | while read -r name version; do
    [ -z "$version" ] && continue
    v="${version#v}"

    # A workspace member: its licence is the workspace's own.
    if [ -d "$WORKSPACE_ROOT/crates/$name" ] || [ -d "$WORKSPACE_ROOT/tools/$name" ]; then
        license=$(grep -m1 '^license' "$WORKSPACE_ROOT/Cargo.toml" | cut -d'"' -f2)
        printf "  %-18s %-10s %-34s (this project)\n" "$name" "$v" "$license"
        continue
    fi

    dir=$(find "$HOME/.cargo/registry/src" -maxdepth 2 -type d -name "$name-$v" 2>/dev/null | head -1)
    if [ -z "$dir" ]; then
        printf "  %-18s %-10s %s\n" "$name" "$v" "NOT VENDORED — run a build first"
        echo "FAILED" >> /tmp/lunalux-license-check.$$
        continue
    fi
    license=$(grep -m1 '^license' "$dir/Cargo.toml" | cut -d'"' -f2)

    verdict="ok"
    case "$license" in
        *MIT*) ;;
        *) verdict="NO MIT ARM" ;;
    esac
    case "$license" in
        *GPL*|*MPL*|*CDDL*|*EPL*) verdict="COPYLEFT" ;;
    esac

    printf "  %-18s %-10s %-34s %s\n" "$name" "$v" "$license" "$verdict"
    [ "$verdict" = "ok" ] || echo "FAILED" >> /tmp/lunalux-license-check.$$
done

if [ -f /tmp/lunalux-license-check.$$ ]; then
    FAILED=$(wc -l < /tmp/lunalux-license-check.$$ | tr -d ' ')
    rm -f /tmp/lunalux-license-check.$$
fi

echo
if [ "$FAILED" -eq 0 ]; then
    echo "PASS — every crate in the linked closure offers an MIT arm, none is copyleft."
    echo "       NOTICE's claim holds."
else
    echo "FAIL — $FAILED crate(s) cannot be taken under MIT. Do not ship this binary."
    echo "       Either drop the dependency or re-open ADR 0003."
fi
exit "$FAILED"
