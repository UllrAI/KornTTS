#!/bin/sh
# Fetch a pinned SDK into the given empty directory.
set -eu
dest=${1:?usage: sh tools/wasi.sh SDK_DIRECTORY}
case "$(uname -s)/$(uname -m)" in
  Linux/x86_64) platform=x86_64-linux; sha=92848e3c1e3ba924d88489232ab916af7e7ff143ae9dd5f0e437ee0ba4e88d72 ;;
  Linux/aarch64) platform=arm64-linux; sha=9f80f1cf1a9fcbcd205a9ac1f0a73b3e979b1f21a91838969429a4fd6401c76d ;;
  Darwin/arm64) platform=arm64-macos; sha=257b6c4cf1fa06006418c59e7c53a5ccf7d7020a8f18698ddef5550c17db3109 ;;
  Darwin/x86_64) platform=x86_64-macos; sha=6499bc021cfe4d9130505ea54e3fa2334c994db8839051fb400eefbbe55f3b52 ;;
  *) echo 'Install wasi-sdk manually for this platform' >&2; exit 1 ;;
esac
mkdir -p "$dest"
[ -z "$(ls -A "$dest")" ] || { echo 'SDK directory must be empty' >&2; exit 1; }
archive=$(mktemp)
trap 'rm -f "$archive"' EXIT
curl -fsSL --retry 3 "https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-35/wasi-sdk-35.0-$platform.tar.gz" -o "$archive"
if command -v sha256sum >/dev/null; then
    echo "$sha  $archive" | sha256sum -c -
else
    echo "$sha  $archive" | shasum -a 256 -c -
fi
tar -xzf "$archive" -C "$dest" --strip-components=1
