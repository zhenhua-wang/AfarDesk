#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
cd "$(dirname "$0")"
sdk=${ANDROID_HOME:-"$HOME/Android/Sdk"}
bt="$sdk/build-tools/${BUILD_TOOLS:-36.0.0}"
platform="$sdk/platforms/${PLATFORM:-android-36.1}/android.jar"
mkdir -p build
if [[ ! -f build/zxing.jar ]]; then
    curl -fsSL https://repo.maven.apache.org/maven2/com/google/zxing/core/3.5.3/core-3.5.3.jar -o build/zxing.jar
fi
echo '8d8064c1636fdaef7189dd9055c7d59950a8940a12f2293956446ec3c109fd82  build/zxing.jar' | sha256sum -c -
tmp=$(mktemp -d "$PWD/build/apk.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/classes" "$tmp/gen"
"$bt/aapt2" compile --dir res -o "$tmp/res.zip"
"$bt/aapt2" link -I "$platform" --manifest AndroidManifest.xml --java "$tmp/gen" \
    -o "$tmp/base.apk" "$tmp/res.zip"
../network/build.sh android "$tmp/lib"
javac --release 8 -encoding UTF-8 -cp "$platform:build/zxing.jar" -d "$tmp/classes" \
    "$tmp/gen/org/afardesk/R.java" src/org/afardesk/*.java
jar cf "$tmp/app.jar" -C "$tmp/classes" .
"$bt/d8" --min-api 26 --lib "$platform" --output "$tmp" "$tmp/app.jar" build/zxing.jar
(cd "$tmp" && jar uf base.apk classes.dex lib)
"$bt/zipalign" -f 4 "$tmp/base.apk" "$tmp/aligned.apk"
key=build/debug.keystore
if [[ ! -f $key ]]; then
    keytool -genkeypair -keystore "$key" -storepass android -keypass android -alias androiddebugkey \
        -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug"
fi
"$bt/apksigner" sign --ks "$key" --ks-pass pass:android --out build/AfarDesk-debug.apk "$tmp/aligned.apk"
"$bt/apksigner" verify build/AfarDesk-debug.apk
