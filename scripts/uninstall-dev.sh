#!/bin/sh
# Remove the per-user development install.
set -eu
DEST="$HOME/Library/Application Support/obs-studio/plugins/lunalux-obs.plugin"
if [ -d "$DEST" ]; then
    rm -rf "$DEST"
    echo "removed: $DEST"
else
    echo "nothing installed at: $DEST"
fi
