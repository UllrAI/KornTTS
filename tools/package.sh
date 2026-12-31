#!/bin/sh
# Package previously tested artifacts and their notices.
set -eu
tag=${1:?version required}
case "$tag" in *[!A-Za-z0-9.-]*) exit 1 ;; esac
out=build/release
mkdir -p "$out"
for name in wasm macos-arm64; do
    folder="korntts-$tag-$name"
    path="$out/$folder"
    mkdir "$path"
    cp -R LICENSE MODEL-LICENSE NOTICE LICENSES "$path/"
    if [ "$name" = wasm ]; then
        cmp build/korntts.wasm web/korntts.wasm
        cp web/korntts.wasm wasm/korntts.mjs "$path/"
    else
        file build/korntts | grep -q 'Mach-O 64-bit executable arm64'
        cp build/korntts "$path/"
    fi
    (cd "$out" && zip -qr "$folder.zip" "$folder")
done
(cd "$out" && shasum -a 256 "korntts-$tag-"*.zip > "SHA256SUMS-$tag.txt")
