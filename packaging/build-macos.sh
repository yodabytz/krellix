#!/bin/bash
set -euo pipefail
[[ $(uname -s) == Darwin ]] || { echo 'macOS packaging must run on macOS.' >&2; exit 1; }
root=$(cd "$(dirname "$0")/.." && pwd)
arch=${KRELLIX_MACOS_ARCH:-$(uname -m)}
case "$arch" in
    x86_64) minimum=12.0 ;;
    arm64) minimum=15.0 ;;
    *) echo "Unsupported macOS architecture: $arch" >&2; exit 1 ;;
esac
[[ "$arch" == "$(uname -m)" ]] || { echo "Use a native $arch macOS runner." >&2; exit 1; }
export KRELLIX_MACOS_ARCH="$arch"
export MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-"$minimum"}
export KRELLIX_BUILD_DIR=${KRELLIX_BUILD_DIR:-"$root/build/macos-$arch"}
export KRELLIX_QT_PREFIX="${KRELLIX_QT_PREFIX:?Set KRELLIX_QT_PREFIX to the native Qt installation}"
cmake -S "$root" -B "$KRELLIX_BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DBUILD_TESTING=ON -DCMAKE_OSX_ARCHITECTURES="$arch" \
    -DKRELLIX_PRERELEASE="${KRELLIX_PRERELEASE:-rc1}" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOSX_DEPLOYMENT_TARGET" -DCMAKE_PREFIX_PATH="$KRELLIX_QT_PREFIX"
cmake --build "$KRELLIX_BUILD_DIR" --parallel "${KRELLIX_BUILD_JOBS:-4}"
ctest --test-dir "$KRELLIX_BUILD_DIR" --output-on-failure
bash "$root/packaging/macos/package-app.sh"
