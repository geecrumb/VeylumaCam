#!/usr/bin/env bash
set -euo pipefail
d=VeylumaCam.AppDir
q=$(qtpaths --query QT_INSTALL_PREFIX)
mkdir -p "$d/lib" "$d/plugins"
cp build/VeylumaCam build/veylumacam-pw "$d/"
cp -L /usr/lib/x86_64-linux-gnu/libOpenGL.so.0 /usr/lib/x86_64-linux-gnu/libEGL.so.1 "$d/lib/"
cp -r legal "$d/"
cp assets/logo.png "$d/veyluma.png"
cp -a ort/lib/libonnxruntime.so* "$d/lib/"
for lib in Core Quick Qml QmlMeta QmlWorkerScript QmlModels Gui Network Widgets Multimedia DBus XcbQpa Concurrent OpenGL Svg WaylandClient WaylandEglClientHwIntegration; do
  if [[ -f "$q/lib/libQt6$lib.so.6" ]]; then cp -L "$q/lib/libQt6$lib.so.6" "$d/lib/"; fi
done
for lib in "$q"/lib/libQt6FFmpegStub*.so.? "$q"/lib/libicu*.so.?? "$q"/lib/libav*.so.?? "$q"/lib/libsw*.so.?; do
  if [[ -f "$lib" ]]; then cp -L "$lib" "$d/lib/"; fi
done
for type in platforms imageformats multimedia styles xcbglintegrations wayland-shell-integration wayland-decoration-client wayland-graphics-integration-client wayland-egl platforminputcontexts; do
  if [[ -d "$q/plugins/$type" ]]; then cp -r "$q/plugins/$type" "$d/plugins/"; fi
done
rm -f "$d/plugins/multimedia/libgstreamermediaplugin.so"
printf '[Paths]\nPlugins=plugins\nLibraries=lib\n' > "$d/qt.conf"
cat > "$d/AppRun" <<'SCRIPT'
#!/bin/sh
cd "$(dirname "$0")" || exit 1
export LD_LIBRARY_PATH="$PWD/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$PWD/plugins"
export QT_MEDIA_BACKEND=ffmpeg
exec "$PWD/VeylumaCam" "$@"
SCRIPT
chmod +x "$d/AppRun"
printf '[Desktop Entry]\nType=Application\nName=VeylumaCam\nExec=VeylumaCam\nIcon=veyluma\nCategories=AudioVideo;Video;\n' > "$d/veyluma.desktop"
LD_LIBRARY_PATH="$PWD/$d/lib" ldd "$d/plugins/multimedia/libffmpegmediaplugin.so" | tee linked.txt
if grep -q "not found" linked.txt; then exit 1; fi
curl -fsSL --retry 3 https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage -o tool
chmod +x tool
target="packages/VeylumaCam-$(cat VERSION)-Linux-x86_64.AppImage"
ARCH=x86_64 ./tool --appimage-extract-and-run "$d" "$target"
env -u LD_LIBRARY_PATH -u QT_PLUGIN_PATH QT_QPA_PLATFORM=offscreen timeout 60 "$target" --appimage-extract-and-run --smoke-test
env -u LD_LIBRARY_PATH -u QT_PLUGIN_PATH QT_QPA_PLATFORM=offscreen timeout 60 "$target" --appimage-extract-and-run --test-record "$PWD/test.mp4"
