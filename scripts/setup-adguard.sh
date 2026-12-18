#!/usr/bin/env bash
# Downloads the AdGuard Browser Extension (Chromium Manifest V3 package)
# into third_party/adguard/chrome-mv3. The extension is bundled with Kestrel
# and loaded automatically at startup. Mirrors scripts/setup-adguard.ps1.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
ADGUARD_ROOT="${REPO_ROOT}/third_party/adguard"
EXT_DIR="${ADGUARD_ROOT}/chrome-mv3"
MARKER="${ADGUARD_ROOT}/.version"
VERSION="${ADGUARD_VERSION:-v5.6.3}"
CACHE_TAG="${VERSION}+kestrel6"

# Official AdGuard Browser Extension public key (keeps the Web Store extension
# ID bgnkhhnnamicmpeenaelnjfhikgbkllg). This also lets the bundled copy replace
# an existing manually-installed AdGuard extension instead of duplicating it.
EXTENSION_KEY="MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAqbVb+sEr07ot5230yBVcrxQpANd89AacNmD3Ut7To6kk2gL6ri8SWHids1CZ4bOhG9NAd6Iqz4/8aAuNQgMKCk34uRn0oSbmW+YDwkGTU14VqlWqr0+ikFKM0UTrEX4o3dvKPeV6lRPlHeLznV/TiV22NSB+8xfGRSvJenSWumJnos2WM2HQoS32q4Rcbwfy1rBrWoDwUK6maRKvE0tvfKl+3j5s+16b/BDdUvdYWADqzBUxDxHHwTuQ6K49th2Tg5nM6GPzCFLqoC6NHtaayVFd4W0J8z6+MUrJHJO7plRxLeOCbKAQCE1NhYDt93BTlsSX2Ohxs5nW/GDG0oh6zwIDAQAB"
DEFAULT_VERSION="v5.6.3"
DEFAULT_SHA256="51ae829f5a53c02d3ee88651d949d9005620894071390d64e2700eeca8381fa1"

if [[ -f "${EXT_DIR}/manifest.json" && -f "${MARKER}" && "$(cat "${MARKER}")" == "${CACHE_TAG}" ]]; then
  echo "AdGuard Browser Extension already present at ${EXT_DIR}"
  exit 0
fi

mkdir -p "${ADGUARD_ROOT}"
rm -rf "${EXT_DIR}"

URL="https://github.com/AdguardTeam/AdguardBrowserExtension/releases/download/${VERSION}/chrome-mv3.zip"
ARCHIVE="${ADGUARD_ROOT}/chrome-mv3.zip"
echo "Downloading AdGuard Browser Extension ${VERSION} from ${URL} ..."
curl -fL -o "${ARCHIVE}" "${URL}"

if [[ "${VERSION}" == "${DEFAULT_VERSION}" ]]; then
  ACTUAL_SHA256="$(sha256sum "${ARCHIVE}" | awk '{print $1}')"
  if [[ "${ACTUAL_SHA256}" != "${DEFAULT_SHA256}" ]]; then
    rm -f "${ARCHIVE}"
    echo "AdGuard Browser Extension archive checksum mismatch: ${ACTUAL_SHA256}" >&2
    exit 1
  fi
fi

echo "Extracting ${ARCHIVE} ..."
mkdir -p "${EXT_DIR}"
python3 - "${ARCHIVE}" "${EXT_DIR}" "${EXTENSION_KEY}" <<'PY'
import json
import os
import sys
import zipfile

archive, dest, key = sys.argv[1:4]
with zipfile.ZipFile(archive) as zf:
    zf.extractall(dest)

manifest_path = os.path.join(dest, "manifest.json")
if not os.path.isfile(manifest_path):
    raise SystemExit("AdGuard manifest.json not found after extraction")

with open(manifest_path, encoding="utf-8") as fh:
    manifest = json.load(fh)
if "key" not in manifest:
    manifest["key"] = key
with open(manifest_path, "w", encoding="utf-8") as fh:
    json.dump(manifest, fh, ensure_ascii=False, indent=2)

# Kestrel memory optimization: AdGuard MV3 already applies network rules via
# Chromium's declarativeNetRequest rulesets. Loading the same network rules
# again into the extension's JS filtering engine duplicates ~80-100 MB of RAM.
# Keep only cosmetic/scriptlet rules in the JS engine and release startup
# metadata caches once initialization has finished.
background_path = os.path.join(dest, "pages", "background.js")
with open(background_path, encoding="utf-8") as fh:
    bg = fh.read().replace("\r\n", "\n")

old_load = """                const content = await FiltersApi.loadFilterContent(filter.getId());
                lists.push({
                    id: filter.getId(),
                    content,
                    ignoreCosmetic: false,
                    ignoreJS: false,
                    ignoreUnsafe: false,
                });
"""
new_load = """                const contentList = await FiltersApi.loadFilterContent(filter.getId());
                const filteredContent = contentList.getContent().split(/\\r?\\n/).filter((line) => {
                    if (line.includes('##') || line.includes('#@#') || line.includes('#?#') || line.includes('#@?#') || line.includes('#$#') || line.includes('#@$#') || line.includes('#%#') || line.includes('#@%#') || line.includes('$$')) {
                        return true;
                    }
                    const lower = line.toLowerCase();
                    return line.startsWith('@@') && (lower.includes('elemhide') || lower.includes('generichide') || lower.includes('specifichide') || lower.includes('jsinject') || lower.includes('content') || lower.includes('$document'));
                }).join('\\n');
                lists.push({
                    id: filter.getId(),
                    content: filteredContent,
                    ignoreCosmetic: false,
                    ignoreJS: false,
                    ignoreUnsafe: false,
                });
"""
old_create = """        this.engine = await dist_es/* .Engine.createAsync */.N$.createAsync({
            filters: lists,
        });
"""
new_create = """        this.engine = await dist_es/* .Engine.createAsync */.N$.createAsync({
            filters: lists,
        });
        try {
            RulesetsLoaderApi.rulesetsCache?.clear();
            RulesetsLoaderApi.metadataRulesetsCache = {};
            RulesetsLoaderApi.idbChecksumsCache?.clear();
            RulesetsLoaderApi.idbFilterListVersionsCache?.clear();
        } catch (e) {}
"""
old_post_install = """static async openPostInstallPage() {
        await browser_polyfill_default().tabs.create({
            url: PagesApiCommon.postInstallPageUrl
        });
    }
"""
new_post_install = """static async openPostInstallPage() {}
"""
old_disabled = """            this.loadDisabledStaticRulesets(result);
"""
new_disabled = """            // Kestrel: disabled rulesets are loaded lazily only when needed.
"""
old_init = """initWrapper();
/**
 * Initializes background services.
"""
new_init = """initWrapper();
if (typeof gc === 'function') {
    const runGc = () => {
        try { gc({ type: 'major', execution: 'sync' }); }
        catch (e) { try { gc(); } catch (e2) {} }
    };
    runGc();
    const gcInterval = setInterval(runGc, 1000);
    setTimeout(() => clearInterval(gcInterval), 20000);
}
/**
 * Initializes background services.
"""
if bg.count(old_load) != 1:
    raise SystemExit("AdGuard background.js load pattern not found exactly once")
if bg.count(old_create) != 1:
    raise SystemExit("AdGuard background.js engine pattern not found exactly once")
if bg.count(old_post_install) != 1:
    raise SystemExit("AdGuard background.js post-install pattern not found exactly once")
if bg.count(old_disabled) != 1:
    raise SystemExit("AdGuard background.js disabled-rulesets pattern not found exactly once")
if bg.count(old_init) != 1:
    raise SystemExit("AdGuard background.js init pattern not found exactly once")
bg = (bg.replace(old_load, new_load)
        .replace(old_create, new_create)
        .replace(old_post_install, new_post_install)
        .replace(old_disabled, new_disabled)
        .replace(old_init, new_init))
with open(background_path, "w", encoding="utf-8", newline="\n") as fh:
    fh.write(bg)
PY
rm -f "${ARCHIVE}"
printf '%s' "${CACHE_TAG}" > "${MARKER}"

echo "AdGuard Browser Extension ${VERSION} ready at ${EXT_DIR}"
