#!/bin/sh
# Build and install the plugin for *this user*, for the development loop.
#
#   scripts/dev-install.sh
#
# Installs to ~/Library/Application Support/obs-studio/plugins/, which is the
# per-user path OBS reads and the one that does not require an administrator.
# (Installing to /Library/... is a known way to annoy people; DistroAV has a
# bug report about exactly that.)
#
# A locally built bundle carries no quarantine attribute, so it loads without
# Gatekeeper involvement — the same user-space, passwordless model the
# engine's own scripts/dev-update.sh uses. Dev installs stay off the .pkg
# path, as they should: the .pkg is the operator's path, not ours.
set -eu

cd "$(dirname "$0")/.."

scripts/build.sh "$@"

DEST="$HOME/Library/Application Support/obs-studio/plugins"
mkdir -p "$DEST"
rm -rf "$DEST/lunalux-obs.plugin"
cp -R build/cmake/lunalux-obs.plugin "$DEST/"

echo
echo "installed: $DEST/lunalux-obs.plugin"
echo "restart OBS, then: + -> LunaLux 2110 Source"
