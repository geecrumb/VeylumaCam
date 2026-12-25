#!/usr/bin/env bash
set -euo pipefail
if [[ -e ort ]]; then
  echo "Use a clean checkout. The ort directory already exists." >&2
  exit 1
fi
case "${RUNNER_OS:-}" in
Linux) arch=linux-x64; sha=8344d55f93d5bc5021ce342db50f62079daf39aaafb5d311a451846228be49b3 ;;
macOS) arch=osx-arm64; sha=cab6dcbd77e7ec775390e7b73a8939d45fec3379b017c7cb74f5b204c1a1cc07 ;;
Windows) arch=win-x64; sha=174c616efc0271194488642a72f1a514e01487da4dfe84c49296d66e40ebe0da ;;
*) echo "Set RUNNER_OS to Linux, Windows or macOS." >&2; exit 1 ;;
esac
verify() { echo "$1  $2" | shasum -a 256 -c -; }
if ! command -v shasum >/dev/null; then verify() { echo "$1  $2" | sha256sum -c -; }; fi
curl -fsSL --retry 3 'https://huggingface.co/senty-au/selfie_multiclass_256x256-ONNX/resolve/main/onnx/model.onnx' -o model.onnx
verify 35ec1ecd9ee7f85073c99c00020b7f6751b69506eeacf683bc8665f6117f85b0 model.onnx
curl -fsSL --retry 3 'https://huggingface.co/opencv/human_segmentation_pphumanseg/resolve/main/human_segmentation_pphumanseg_2023mar.onnx' -o portrait.onnx ||
  curl -fsSL --retry 3 'https://media.githubusercontent.com/media/opencv/opencv_zoo/main/models/human_segmentation_pphumanseg/human_segmentation_pphumanseg_2023mar.onnx' -o portrait.onnx
verify 552d8a984054e59b5d773d24b9b12022b22046ceb2bbc4c9aaeaceb36a9ddf24 portrait.onnx
curl -fsSL --retry 3 'https://github.com/PeterL1n/RobustVideoMatting/releases/download/v1.0.0/rvm_mobilenetv3_fp32.onnx' -o rvm.onnx
verify 88d4531297118f595bf2fd60f6f566aec2e559393802d1f436c380f0cbbd2828 rvm.onnx
ext=tgz
if [[ $arch == win* ]]; then ext=zip; fi
pkg=onnxruntime-$arch-1.22.0
curl -fsSL --retry 3 "https://github.com/microsoft/onnxruntime/releases/download/v1.22.0/$pkg.$ext" -o "ort.$ext"
verify "$sha" "ort.$ext"
if [[ $ext = zip ]]; then cmake -E tar xf ort.zip; else tar xzf ort.tgz; fi
mv "$pkg" ort
mkdir -p legal packages
cp ort/LICENSE legal/ONNXRuntime.txt
cp ort/ThirdPartyNotices.txt legal/ONNX-ThirdPartyNotices.txt
cp model/LICENSE.txt legal/Apache-2.0.txt
cp packaging/NOTICE.txt model/RVM-LICENSE.txt legal/
for item in LGPL-3.0-only GPL-3.0-only; do
  curl -fsSL --retry 3 "https://raw.githubusercontent.com/spdx/license-list-data/main/text/$item.txt" -o "legal/$item.txt"
done
