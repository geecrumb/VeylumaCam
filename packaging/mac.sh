#!/bin/bash
set -euo pipefail
app=build/VeylumaCam.app
mkdir -p "$app/Contents/Frameworks" "$app/Contents/Resources" disk
cp -R legal "$app/Contents/Resources/"
cp -a ort/lib/libonnxruntime*.dylib "$app/Contents/Frameworks/"
plutil -replace NSCameraUsageDescription -string 'Display and edit your camera feed locally.' "$app/Contents/Info.plist"
mkdir logo.iconset
for n in 16 32 128 256 512; do
  sips -z "$n" "$n" assets/logo.png --out "logo.iconset/icon_${n}x${n}.png" >/dev/null
  sips -z "$((n*2))" "$((n*2))" assets/logo.png --out "logo.iconset/icon_${n}x${n}@2x.png" >/dev/null
done
iconutil -c icns logo.iconset -o "$app/Contents/Resources/logo.icns"
plutil -replace CFBundleIconFile -string logo.icns "$app/Contents/Info.plist"
macdeployqt "$app" -always-overwrite -verbose=1
codesign --force --deep --sign - "$app"
codesign --verify --deep "$app"
env -u DYLD_LIBRARY_PATH -u QT_PLUGIN_PATH QT_QPA_PLATFORM=cocoa "$app/Contents/MacOS/VeylumaCam" --smoke-test
env -u DYLD_LIBRARY_PATH -u QT_PLUGIN_PATH QT_QPA_PLATFORM=cocoa "$app/Contents/MacOS/VeylumaCam" --test-record "$PWD/test.mp4"
ditto "$app" disk/VeylumaCam.app
ln -s /Applications disk/Applications
hdiutil create -volname VeylumaCam -srcfolder disk -format UDZO "packages/VeylumaCam-$(cat VERSION)-macOS-arm64.dmg"
