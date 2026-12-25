#!/bin/bash
set -eu
mkdir -p mac-build
xcrun swiftc -swift-version 5 -target arm64-apple-macos13.0 native/mac/main.swift -o mac-build/VeylumaCamera
xcrun clang -dynamiclib -fobjc-arc -mmacosx-version-min=13.0 native/mac/bridge.m \
  -framework Foundation -framework CoreMediaIO -framework CoreMedia -framework CoreVideo \
  -framework SystemExtensions -o mac-build/libveyluma.dylib
