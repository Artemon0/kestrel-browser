#!/usr/bin/env bash
# Packages the Linux build of Kestrel Browser into dist/:
#   - dist/kestrel-<version>-linux-x64.tar.gz
#   - dist/kestrel_<version>_amd64.deb (when dpkg-deb is available)
#
# Expects a completed build in build/ (scripts run from the repository root).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${REPO_ROOT}/build"
DIST_DIR="${REPO_ROOT}/dist"
VERSION="${KESTREL_VERSION:-1.0.0}"
ARCH="x64"
DEB_ARCH="amd64"

if [[ ! -x "${BUILD_DIR}/kestrel" ]]; then
  echo "build/kestrel not found. Build the project first." >&2
  exit 1
fi

STAGE_ROOT="$(mktemp -d)"
trap 'rm -rf "${STAGE_ROOT}"' EXIT
APP_DIR="${STAGE_ROOT}/kestrel"

mkdir -p "${APP_DIR}/resources"

# Main executable.
cp "${BUILD_DIR}/kestrel" "${APP_DIR}/kestrel"
chmod +x "${APP_DIR}/kestrel"

# CEF runtime shared libraries and data files copied next to the binary by CMake.
shopt -s nullglob
for f in "${BUILD_DIR}"/*.so "${BUILD_DIR}"/*.so.* "${BUILD_DIR}"/*.pak \
         "${BUILD_DIR}"/*.dat "${BUILD_DIR}"/*.bin "${BUILD_DIR}"/*.json \
         "${BUILD_DIR}"/chrome-sandbox; do
  [[ -e "$f" ]] || continue
  cp -a "$f" "${APP_DIR}/"
done
for d in locales swiftshader; do
  if [[ -d "${BUILD_DIR}/${d}" ]]; then
    cp -a "${BUILD_DIR}/${d}" "${APP_DIR}/"
  fi
done
shopt -u nullglob

# Bundled resources: AdGuard Browser Extension and app icon.
$adguardSrc="${BUILD_DIR}/resources/adguard"
if [[ ! -f "${adguardSrc}/chrome-mv3/manifest.json" && -f "${REPO_ROOT}/third_party/adguard/chrome-mv3/manifest.json" ]]; then
  adguardSrc="${REPO_ROOT}/third_party/adguard"
fi
if [[ -f "${adguardSrc}/chrome-mv3/manifest.json" ]]; then
  mkdir -p "${APP_DIR}/resources/adguard"
  cp -a "${adguardSrc}/chrome-mv3" "${APP_DIR}/resources/adguard/"
else
  echo "Warning: AdGuard Browser Extension not found; run scripts/setup-adguard.sh before packaging." >&2
fi
if [[ -f "${REPO_ROOT}/resources/kestrel.png" ]]; then
  cp "${REPO_ROOT}/resources/kestrel.png" "${APP_DIR}/resources/"
fi

mkdir -p "${DIST_DIR}"
TARBALL="${DIST_DIR}/kestrel-${VERSION}-linux-${ARCH}.tar.gz"
tar -C "${STAGE_ROOT}" -czf "${TARBALL}" kestrel
echo "Created ${TARBALL}"

if command -v dpkg-deb >/dev/null 2>&1; then
  DEB_ROOT="${STAGE_ROOT}/deb"
  mkdir -p \
    "${DEB_ROOT}/DEBIAN" \
    "${DEB_ROOT}/opt/kestrel" \
    "${DEB_ROOT}/usr/bin" \
    "${DEB_ROOT}/usr/share/applications" \
    "${DEB_ROOT}/usr/share/icons/hicolor/256x256/apps"

  cp -a "${APP_DIR}/." "${DEB_ROOT}/opt/kestrel/"
  ln -sf /opt/kestrel/kestrel "${DEB_ROOT}/usr/bin/kestrel"
  cp "${REPO_ROOT}/resources/kestrel.desktop" \
     "${DEB_ROOT}/usr/share/applications/kestrel.desktop"
  cp "${REPO_ROOT}/resources/kestrel.png" \
     "${DEB_ROOT}/usr/share/icons/hicolor/256x256/apps/kestrel.png"

  INSTALLED_KB="$(du -sk "${DEB_ROOT}/opt" | cut -f1)"
  cat > "${DEB_ROOT}/DEBIAN/control" <<EOF
Package: kestrel-browser
Version: ${VERSION}
Section: web
Priority: optional
Architecture: ${DEB_ARCH}
Depends: libgtk-3-0t64 | libgtk-3-0, libgdk-pixbuf-2.0-0t64 | libgdk-pixbuf-2.0-0, libx11-6
Installed-Size: ${INSTALLED_KB}
Maintainer: Kestrel Browser <kestrel@users.noreply.github.com>
Description: Fast lightweight Chromium-based web browser with built-in ad blocking
 Kestrel Browser is a C++20 browser built on the Chromium Embedded Framework
 with the native Chromium UI, tabbed browsing and the bundled AdGuard Browser
 Extension for ad blocking.
EOF

  DEB_PATH="${DIST_DIR}/kestrel_${VERSION}_${DEB_ARCH}.deb"
  dpkg-deb --build "${DEB_ROOT}" "${DEB_PATH}"
  echo "Created ${DEB_PATH}"
else
  echo "dpkg-deb not found; skipping .deb package."
fi
