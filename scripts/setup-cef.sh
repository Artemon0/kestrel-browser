#!/usr/bin/env bash
# Downloads the latest stable CEF Linux64 minimal binary distribution into
# third_party/cef. Mirrors scripts/setup-cef.ps1 for Windows.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
CEF_DIR="${REPO_ROOT}/third_party/cef"
THIRD_PARTY="${REPO_ROOT}/third_party"

if [[ -f "${CEF_DIR}/cmake/FindCEF.cmake" ]]; then
  echo "CEF SDK already present at ${CEF_DIR}"
  exit 0
fi

mkdir -p "${THIRD_PARTY}"

echo "Querying latest stable CEF Linux64 minimal build..."
INDEX_FILE="${THIRD_PARTY}/cef_index.json"
curl -fsSL -o "${INDEX_FILE}" https://cef-builds.spotifycdn.com/index.json

FILE_NAME="$(
  python3 - "${INDEX_FILE}" <<'PY'
import json, sys
with open(sys.argv[1], encoding="utf-8") as fh:
    idx = json.load(fh)
versions = idx.get("linux64", {}).get("versions", [])
stable = [v for v in versions if v.get("channel") == "stable"]
if not stable:
    sys.exit("No stable Linux64 CEF build found in index.json")
version = stable[0]
minimal = [f for f in version.get("files", []) if f.get("type") == "minimal"]
if not minimal:
    sys.exit("No minimal CEF package found for the latest stable version")
print(minimal[0]["name"])
PY
)"
rm -f "${INDEX_FILE}"

URL="https://cef-builds.spotifycdn.com/${FILE_NAME}"
ARCHIVE="${THIRD_PARTY}/cef.tar.xz"
echo "Downloading ${URL} ..."
curl -fL -o "${ARCHIVE}" "${URL}"

echo "Extracting ${ARCHIVE} ..."
cmake -E tar xJf "${ARCHIVE}" --cd "${THIRD_PARTY}"
rm -f "${ARCHIVE}"

EXTRACTED="$(find "${THIRD_PARTY}" -maxdepth 1 -type d -name 'cef_binary_*' | head -n 1)"
if [[ -z "${EXTRACTED}" ]]; then
  echo "Extracted CEF folder not found" >&2
  exit 1
fi
if [[ -d "${CEF_DIR}" ]]; then
  rm -rf "${CEF_DIR}"
fi
mv "${EXTRACTED}" "${CEF_DIR}"

echo "CEF SDK ready at ${CEF_DIR}"
