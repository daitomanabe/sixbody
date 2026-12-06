#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."

info=app/Sources/Application.swift
version=$(sed -nE 's/.*static let version = "([^"]+)".*/\1/p' "$info")
build=$(sed -nE 's/.*static let build = "([^"]+)".*/\1/p' "$info")
identifier=$(sed -nE 's/.*static let identifier = "([^"]+)".*/\1/p' "$info")
test -n "$version" && test -n "$build" && test -n "$identifier"

swift build -c release --product SIXBODY
bin=$(swift build -c release --show-bin-path)
mkdir -p build
stage=$(mktemp -d "${PWD}/build/.sixbody-package.XXXXXX")
app="$stage/SIXBODY.app"
final="${PWD}/build/SIXBODY.app"
cleanup() {
    if [[ -e "$stage/previous.app" && ! -e "$final" ]]; then
        mv "$stage/previous.app" "$final"
    fi
    rm -rf "$stage"
}
trap cleanup EXIT

mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" "$stage/SIXBODY.iconset"
cp "$bin/SIXBODY" "$app/Contents/MacOS/SIXBODY"
swift app/Packaging/make_icon.swift "$stage/SIXBODY.iconset"
iconutil -c icns "$stage/SIXBODY.iconset" -o "$app/Contents/Resources/SIXBODY.icns"

cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleName</key><string>SIXBODY</string>
    <key>CFBundleDisplayName</key><string>SIXBODY</string>
    <key>CFBundleIdentifier</key><string>${identifier}</string>
    <key>CFBundleExecutable</key><string>SIXBODY</string>
    <key>CFBundleIconFile</key><string>SIXBODY.icns</string>
    <key>CFBundleShortVersionString</key><string>${version}</string>
    <key>CFBundleVersion</key><string>${build}</string>
    <key>LSApplicationCategoryType</key><string>public.app-category.music</string>
    <key>LSMinimumSystemVersion</key><string>14.0</string>
    <key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST

plutil -lint "$app/Contents/Info.plist"
xattr -cr "$app"
codesign --force --sign - "$app"
codesign --verify --strict --deep "$app"
if [[ -e "$final" ]]; then mv "$final" "$stage/previous.app"; fi
mv "$app" "$final"
printf 'Built %s (%s)\n' "$final" "$version"
