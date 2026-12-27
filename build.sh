#!/usr/bin/env bash
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SRC_DIR="${HERE}/konsole-src"
BUILD_DIR="${HERE}/build"

KONSOLE_VER="$(pacman -Q konsole | awk '{print $2}' | cut -d- -f1)"
echo "Installed konsole: ${KONSOLE_VER}"

# The headers must match the installed libraries exactly, so replace the
# checkout after an update of Konsole.
if [[ "$(git -C "${SRC_DIR}" describe --tags 2>/dev/null)" != "v${KONSOLE_VER}" ]]; then
    rm -rf "${SRC_DIR}"
    git clone --depth=1 --branch "v${KONSOLE_VER}" -c advice.detachedHead=false \
        https://invent.kde.org/utilities/konsole.git "${SRC_DIR}"
fi

cmake -S "${HERE}" -B "${BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DKONSOLE_SOURCE_DIR="${SRC_DIR}"

cmake --build "${BUILD_DIR}" -j"$(nproc)"

echo
echo "Built: ${BUILD_DIR}/bin/konsole_kineticscrollplugin.so"
echo "Test with:"
echo "  ctest --test-dir ${BUILD_DIR} --output-on-failure"
echo "Install with:"
echo "  pkexec cmake --install ${BUILD_DIR}"
echo "Then fully quit and restart Konsole."
