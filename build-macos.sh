#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
cmake -S . -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES='arm64;x86_64' -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build --config Release --parallel
find build/RebelsTune_artefacts/Release -type d \( -name '*.app' -o -name '*.vst3' -o -name '*.component' \) -prune -exec codesign --force --deep --sign - {} \;
