#!/bin/bash
# Builds DasSim.app: the Swift launcher plus DasSim's simulator sources.
#
#   scripts/build-app.sh <version> <output-dir>
#
# Leaves <output-dir>/DasSim.app, a universal (arm64 + x86_64) bundle, UNSIGNED.
# The release workflow signs and notarises it; locally, ad-hoc sign it to try:
#   codesign --force --sign - dist/DasSim.app && open dist/DasSim.app
#
# Needs only Xcode or the Command Line Tools (swiftc, lipo, iconutil; Xcode's
# actool for the Light/Dark icon). The app itself needs PlatformIO and SDL2 at run time, which the Homebrew cask
# installs (depends_on formula), so nothing is bundled in Contents/Frameworks.
set -euo pipefail

version="${1:?usage: scripts/build-app.sh <version> <output-dir>}"
out="${2:?usage: scripts/build-app.sh <version> <output-dir>}"
root="$(cd "$(dirname "$0")/.." && pwd)"
min_macos=13.0

app="$out/DasSim.app"
rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources/DasSim"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# 1. The launcher, once per architecture, then glued into one universal binary.
for arch in arm64 x86_64; do
  xcrun swiftc -O -parse-as-library \
    -target "$arch-apple-macos$min_macos" \
    -o "$work/DasSim-$arch" "$root/app/DasSimApp.swift"
done
lipo -create -output "$app/Contents/MacOS/DasSim" "$work/DasSim-arm64" "$work/DasSim-x86_64"

# 2. The simulator sources the launcher builds firmware against.
cp -R "$root/src" "$root/include" "$root/scripts" "$root/library.json" "$app/Contents/Resources/DasSim/"
rm -f "$app/Contents/Resources/DasSim/scripts/build-app.sh"
find "$app/Contents/Resources/DasSim" \( -name '.pio' -o -name '__pycache__' -o -name '.DS_Store' \) -prune -exec rm -rf {} +

# 3. Icon and Info.plist. DasSim.icns is the icon on macOS 13 to 15. On macOS
# 26 and later the Icon Composer icon (DasSim.icon) wins: it follows Light,
# Dark, tinted and clear. Compiling it needs Xcode's actool; with only the
# Command Line Tools the app ships the .icns alone.
cp "$root/packaging/icon/DasSim.icns" "$app/Contents/Resources/DasSim.icns"
if xcrun --find actool >/dev/null 2>&1; then
  xcrun actool "$root/packaging/icon/DasSim.icon" --compile "$work" --platform macosx \
    --minimum-deployment-target "$min_macos" --app-icon DasSim \
    --output-partial-info-plist "$work/icon.plist" >/dev/null
  cp "$work/Assets.car" "$app/Contents/Resources/Assets.car"
else
  echo "build-app.sh: no actool (needs Xcode), so no Light/Dark icon; using DasSim.icns only" >&2
fi
build="$(git -C "$root" rev-list --count HEAD 2>/dev/null || echo 1)"
cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>DasSim</string>
  <key>CFBundleDisplayName</key><string>DasSim</string>
  <key>CFBundleIdentifier</key><string>dev.dassim.DasSim</string>
  <key>CFBundleExecutable</key><string>DasSim</string>
  <key>CFBundleIconFile</key><string>DasSim</string>
  <key>CFBundleIconName</key><string>DasSim</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>${version}</string>
  <key>CFBundleVersion</key><string>${build}</string>
  <key>LSMinimumSystemVersion</key><string>${min_macos}</string>
  <key>LSApplicationCategoryType</key><string>public.app-category.developer-tools</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSHumanReadableCopyright</key><string>Free and open source.</string>
</dict>
</plist>
PLIST

echo "Built $app ($version, $(lipo -archs "$app/Contents/MacOS/DasSim"))"
