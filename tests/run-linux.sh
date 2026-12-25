#!/usr/bin/env bash
# Run from the repository root after compilation. APP can override the binary path.
set -euo pipefail
out="$PWD/build/checks"
app=${APP:-build/VeylumaCam}
test -x "$app"
mkdir -p "$out/lib"
cp -L ort/lib/libonnxruntime.so.1 "$out/lib/"
export QT_QPA_PLATFORM=offscreen
rcc=$(command -v rcc || printf '%s/rcc' "$(qtpaths --query QT_INSTALL_LIBEXECS)")
"$rcc" --pass 1 --no-compress tests/resources.qrc -o "$out/resources.cpp"
g++ -std=c++17 -O2 -fPIC -c "$out/resources.cpp" -o "$out/stage.o" $(pkg-config --cflags Qt6Core)
"$rcc" --pass 2 --no-compress --temp "$out/stage.o" tests/resources.qrc -o "$out/resources.o"
build_test() {
  g++ -std=c++17 -O2 -Wno-deprecated-declarations -fPIC -Iort/include -Icpp "$1" \
      -DVEYLUMACAM_VERSION="\"$(cat VERSION)\"" "$out/resources.o" -o "$2" \
      -Lort/lib -Wl,-rpath,'$ORIGIN/lib' -lonnxruntime $(pkg-config --cflags --libs Qt6Widgets Qt6Concurrent Qt6Multimedia)
}
build_test tests/benchmark.cpp "$out/benchmark"
build_test tests/steadiness.cpp "$out/steadiness"
build_test tests/ui.cpp "$out/ui"
timeout 20 "$out/ui"
mkdir -p "$out/queue-test"
gcc tests/check-output.c -O2 $(pkg-config --cflags --libs libpipewire-0.3) -o "$out/queue-test/veylumacam-pw"
cp "$app" "$out/queue-test/VeylumaCam"
(
  cd "$out/queue-test"
  rm -f output-check.txt
  LD_LIBRARY_PATH="$out/lib" timeout 20 ./VeylumaCam --test-camera --quality-output
  cat output-check.txt
)
"$out/benchmark"
"$out/steadiness"
if [[ -n "${SAMPLE_IMAGE:-}" ]]; then
  build_test tests/screenshots.cpp "$out/screenshots"
  mkdir -p "$out/screens"
  timeout 30 "$out/screenshots" "$SAMPLE_IMAGE" "$out/screens"
fi
