#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
if ! command -v cargo >/dev/null && [[ -x "$root/build-net/rust/bin/cargo" ]]; then
    export PATH="$root/build-net/rust/bin:$PATH"
    export CARGO_HOME="$root/build-net/cargo"
fi
export CARGO_TARGET_DIR=${CARGO_TARGET_DIR:-"$root/build-net/target"}
export CARGO_BUILD_JOBS=${CARGO_BUILD_JOBS:-4}
build=(cargo rustc --manifest-path "$root/network/Cargo.toml" --locked --release --lib)
if [[ $1 == linux ]]; then
    "${build[@]}" --crate-type staticlib
    cp "$CARGO_TARGET_DIR/release/libafarnet.a" "$2"
    exit
fi
sdk=${ANDROID_HOME:-"$HOME/Android/Sdk"}
ndk=${ANDROID_NDK_HOME:-"$sdk/ndk/$(ls "$sdk/ndk" | sort -V | tail -1)"}
bin="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin"
export PATH="$bin:$PATH"
for abi in ${ABIS:-arm64-v8a armeabi-v7a x86_64 x86}; do
    case $abi in
        arm64-v8a) target=aarch64-linux-android ;;
        armeabi-v7a) target=armv7-linux-androideabi ;;
        x86_64) target=x86_64-linux-android ;;
        x86) target=i686-linux-android ;;
        *) echo "Unsupported ABI $abi" >&2; exit 1 ;;
    esac
    var=${target//-/_}
    clang="$bin/${target/armv7-/armv7a-}26-clang"
    env "CARGO_TARGET_${var^^}_LINKER=$clang" "CC_$var=$clang" "AR_$var=$bin/llvm-ar" \
        "${build[@]}" --target "$target" --crate-type cdylib -- -C link-arg=-Wl,-z,max-page-size=16384
    mkdir -p "$2/$abi"
    cp "$CARGO_TARGET_DIR/$target/release/libafarnet.so" "$2/$abi"
done
