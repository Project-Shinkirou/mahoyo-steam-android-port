#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
python3 shinki/prepare.py
cargo build --locked --manifest-path shinki/media/Cargo.toml --target-dir build/media
cmake -S shinki -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release "-DMAHOYO_MEDIA=$PWD/build/media/debug/libmahoyo_media.so"
cmake --build build/linux --target shinki_emu_mahoyo
cp ../CoreKit-gles/Assets/Fonts/*.ttf build/linux/
python3 shinki/package.py linux
python3 shinki/check_packages.py
