#!/bin/bash
# Build dist/LunaLux-OBS-<version>-macos-arm64.pkg — a double-clickable
# installer for the plugin.
#
#   scripts/package.sh
#
# It installs one thing, `lunalux-obs.plugin`, into
#   ~/Library/Application Support/obs-studio/plugins/
# which is the **per-user** path OBS reads. That is deliberate and it is why
# this installer asks for no password: installing an OBS plugin into
# /Library/Application Support is a known way to annoy people (DistroAV has
# a bug report about exactly that), and a plugin for a third-party app that
# may not even be installed has no business in a system location.
#
# A SEPARATE .pkg from the engine's, on purpose. `lunalux-engine`'s
# installer puts apps in /Applications and grants BPF permission as root;
# folding this in as an optional component is possible, and it would mix a
# GPL artifact into the permissive repo's release pipeline — which is the
# one thing ADR 0003's repo boundary exists to prevent.
#
# UNSIGNED, like the engine's own .pkg today: Gatekeeper blocks it on
# double-click and calls it malware, and the way through is System Settings
# -> Privacy & Security -> Open Anyway after the first blocked attempt.
# Developer ID signing, notarisation and stapling are O-04's work, together
# with the CI matrix that rebuilds against a new OBS major. What this script
# does now is prove the *packaging* end of that: a payload, a bundle
# identifier, a version, a user-domain install location and an installer
# that runs.
#
# DO NOT PUT THE OUTPUT OF THIS SCRIPT ANYWHERE PUBLIC while this repo is
# private. A public binary entitles its recipients to the corresponding
# source; the repo opens and the first public binary ships together, never
# one before the other.
#
# Apple Silicon only.
set -euo pipefail
cd "$(dirname "$0")/.."

[ "$(uname -m)" = "arm64" ] || { echo "error: arm64 macOS only" >&2; exit 1; }

VERSION=$(grep -m1 'project(lunalux-obs VERSION' CMakeLists.txt | sed 's/.*VERSION \([0-9.]*\).*/\1/')
[ -n "$VERSION" ] || { echo "error: could not read the version from CMakeLists.txt" >&2; exit 1; }

PKG_ID="com.lunalux2110.obs.pkg"
DIST="dist"
PAYLOAD="$DIST/payload"
COMPONENT="$DIST/component.pkg"
DIST_XML="$DIST/distribution.xml"
RESOURCES="$DIST/resources"
OUT="$DIST/LunaLux-OBS-${VERSION}-macos-arm64.pkg"

echo "==> building"
scripts/build.sh

echo "==> license hygiene"
# Refuses to package a binary whose linked closure cannot be taken under
# MIT. A licence defect shipped in a binary is the one mistake here a patch
# release cannot fix, so the gate is in the packaging step and not in a
# reviewer's memory.
scripts/license-check.sh

rm -rf "$PAYLOAD" "$COMPONENT" "$DIST_XML" "$RESOURCES"
mkdir -p "$PAYLOAD" "$RESOURCES"

echo "==> staging"
cp -R build/cmake/lunalux-obs.plugin "$PAYLOAD/"
# The GPL travels with the binary, not only with the repo.
cp LICENSE "$PAYLOAD/lunalux-obs.plugin/Contents/Resources/LICENSE"
cp NOTICE "$PAYLOAD/lunalux-obs.plugin/Contents/Resources/NOTICE"
# The bundle's seal covers its Resources, so it is re-signed after they land.
codesign --force --sign - --timestamp=none "$PAYLOAD/lunalux-obs.plugin"

cat > "$RESOURCES/welcome.html" <<'HTML'
<html><body style="font-family: -apple-system; font-size: 13px;">
<h2>LunaLux 2110 for OBS Studio</h2>
<p>Installs a <b>LunaLux 2110 Source</b> into OBS: paste an ST&nbsp;2110-20
stream's SDP, pick a network interface, and the stream appears in your
canvas.</p>
<p>It installs into your own Library folder, so no administrator password is
needed and nothing outside your account is touched.</p>
<p><b>Restart OBS after installing.</b> Then click <b>+</b> under Sources and
choose <b>LunaLux 2110 Source</b>.</p>
<p>Apple Silicon Macs only. Built and tested against the OBS version named in
the release notes; an OBS major upgrade needs a matching plugin build.</p>
<p>This plugin is free software under the GNU GPL, version 2 or later.</p>
</body></html>
HTML

cat > "$RESOURCES/conclusion.html" <<'HTML'
<html><body style="font-family: -apple-system; font-size: 13px;">
<h2>Installed</h2>
<p><b>Quit and reopen OBS</b>, then click <b>+</b> under Sources and choose
<b>LunaLux 2110 Source</b>.</p>
<p>To remove it, delete:<br>
<code>~/Library/Application Support/obs-studio/plugins/lunalux-obs.plugin</code></p>
</body></html>
HTML

echo "==> pkgbuild"
pkgbuild --root "$PAYLOAD" \
    --identifier "$PKG_ID" \
    --version "$VERSION" \
    --install-location "Library/Application Support/obs-studio/plugins" \
    "$COMPONENT"

echo "==> productbuild"
cat > "$DIST_XML" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="1">
    <title>LunaLux 2110 for OBS</title>
    <organization>com.lunalux2110</organization>
    <!--
      The user's home, and only the user's home. This is what makes the
      installer passwordless and keeps the plugin out of any location
      another account can see.
    -->
    <domains enable_anywhere="false" enable_currentUserHome="true" enable_localSystem="false"/>
    <!--
      hostArchitectures is not optional on Apple Silicon. Without it the
      Installer assumes a distribution package might host x86_64 content and
      prompts a clean arm64 Mac to install Rosetta before it will open the
      .pkg at all — for a payload that is arm64 and nothing else.
    -->
    <options customize="never" require-scripts="false" hostArchitectures="arm64"/>
    <welcome file="welcome.html"/>
    <conclusion file="conclusion.html"/>
    <license file="LICENSE"/>
    <choices-outline>
        <line choice="default"/>
    </choices-outline>
    <choice id="default" title="LunaLux 2110 for OBS">
        <pkg-ref id="$PKG_ID"/>
    </choice>
    <pkg-ref id="$PKG_ID" version="$VERSION" onConclusion="none">component.pkg</pkg-ref>
</installer-gui-script>
XML

cp LICENSE "$RESOURCES/LICENSE"

productbuild --distribution "$DIST_XML" \
    --package-path "$DIST" \
    --resources "$RESOURCES" \
    "$OUT"

rm -rf "$PAYLOAD" "$COMPONENT" "$DIST_XML" "$RESOURCES"

echo
echo "built: $OUT ($(du -h "$OUT" | cut -f1))"
echo
echo "Unsigned. Gatekeeper will block it on first double-click; System Settings"
echo "-> Privacy & Security -> Open Anyway is the way through. Signing and"
echo "notarisation are O-04."
echo
echo "This repo is private: do not publish this file until the repo opens."
