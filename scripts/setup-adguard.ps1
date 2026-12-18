# Downloads the AdGuard Browser Extension (Chromium Manifest V3 package)
# into third_party/adguard/chrome-mv3. The extension is bundled with Kestrel
# and loaded automatically at startup.
param(
    [string]$Version = "v5.6.3"
)

$ErrorActionPreference = "Stop"

$repoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$adguardRoot = Join-Path $repoRoot "third_party\adguard"
$extDir = Join-Path $adguardRoot "chrome-mv3"
$marker = Join-Path $adguardRoot ".version"
$cacheTag = "$Version+kestrel6"

# Official AdGuard Browser Extension public key (keeps the Web Store extension
# ID bgnkhhnnamicmpeenaelnjfhikgbkllg). This also lets the bundled copy replace
# an existing manually-installed AdGuard extension instead of duplicating it.
$extensionKey = "MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAqbVb+sEr07ot5230yBVcrxQpANd89AacNmD3Ut7To6kk2gL6ri8SWHids1CZ4bOhG9NAd6Iqz4/8aAuNQgMKCk34uRn0oSbmW+YDwkGTU14VqlWqr0+ikFKM0UTrEX4o3dvKPeV6lRPlHeLznV/TiV22NSB+8xfGRSvJenSWumJnos2WM2HQoS32q4Rcbwfy1rBrWoDwUK6maRKvE0tvfKl+3j5s+16b/BDdUvdYWADqzBUxDxHHwTuQ6K49th2Tg5nM6GPzCFLqoC6NHtaayVFd4W0J8z6+MUrJHJO7plRxLeOCbKAQCE1NhYDt93BTlsSX2Ohxs5nW/GDG0oh6zwIDAQAB"
$defaultVersion = "v5.6.3"
$defaultSha256 = "51AE829F5A53C02D3EE88651D949D9005620894071390D64E2700EECA8381FA1"

if ((Test-Path (Join-Path $extDir "manifest.json")) -and
    (Test-Path $marker) -and
    ((Get-Content $marker -Raw).Trim() -eq $cacheTag)) {
    Write-Host "AdGuard Browser Extension already present at $extDir"
    exit 0
}

New-Item -ItemType Directory -Force -Path $adguardRoot | Out-Null
if (Test-Path $extDir) {
    Remove-Item -Recurse -Force $extDir
}

$url = "https://github.com/AdguardTeam/AdguardBrowserExtension/releases/download/$Version/chrome-mv3.zip"
$archive = Join-Path $adguardRoot "chrome-mv3.zip"
Write-Host "Downloading AdGuard Browser Extension $Version from $url ..."
curl.exe -fL -o $archive $url
if ($LASTEXITCODE -ne 0) { throw "Failed to download AdGuard Browser Extension" }

if ($Version -eq $defaultVersion) {
    $actualHash = (Get-FileHash $archive -Algorithm SHA256).Hash
    if ($actualHash -ne $defaultSha256) {
        Remove-Item -Force $archive -ErrorAction SilentlyContinue
        throw "AdGuard Browser Extension archive checksum mismatch: $actualHash"
    }
}

Write-Host "Extracting $archive ..."
try {
    Expand-Archive -Path $archive -DestinationPath $extDir -Force
} finally {
    Remove-Item -Force $archive -ErrorAction SilentlyContinue
}

# Inject the official public key so the unpacked extension gets a stable ID.
$manifestPath = Join-Path $extDir "manifest.json"
if (-not (Test-Path $manifestPath)) { throw "AdGuard manifest.json not found after extraction" }
$manifest = Get-Content $manifestPath -Raw | ConvertFrom-Json
if (-not $manifest.PSObject.Properties.Name.Contains("key")) {
    $manifest | Add-Member -NotePropertyName "key" -NotePropertyValue $extensionKey
}
$json = $manifest | ConvertTo-Json -Depth 100
[System.IO.File]::WriteAllText($manifestPath, $json, [System.Text.UTF8Encoding]::new($false))

# Kestrel memory optimization: AdGuard MV3 already applies network rules via
# Chromium's declarativeNetRequest rulesets. Loading the same network rules
# again into the extension's JS filtering engine duplicates ~80-100 MB of RAM.
# Keep only cosmetic/scriptlet rules in the JS engine and release startup
# metadata caches once initialization has finished.
$backgroundPath = Join-Path $extDir "pages\background.js"
$bg = [System.IO.File]::ReadAllText($backgroundPath)
$bg = $bg.Replace("`r`n", "`n")

$oldLoad = @'
                const content = await FiltersApi.loadFilterContent(filter.getId());
                lists.push({
                    id: filter.getId(),
                    content,
                    ignoreCosmetic: false,
                    ignoreJS: false,
                    ignoreUnsafe: false,
                });
'@.Replace("`r`n", "`n")
$newLoad = @'
                const contentList = await FiltersApi.loadFilterContent(filter.getId());
                const filteredContent = contentList.getContent().split(/\r?\n/).filter((line) => {
                    if (line.includes('##') || line.includes('#@#') || line.includes('#?#') || line.includes('#@?#') || line.includes('#$#') || line.includes('#@$#') || line.includes('#%#') || line.includes('#@%#') || line.includes('$$')) {
                        return true;
                    }
                    const lower = line.toLowerCase();
                    return line.startsWith('@@') && (lower.includes('elemhide') || lower.includes('generichide') || lower.includes('specifichide') || lower.includes('jsinject') || lower.includes('content') || lower.includes('$document'));
                }).join('\n');
                lists.push({
                    id: filter.getId(),
                    content: filteredContent,
                    ignoreCosmetic: false,
                    ignoreJS: false,
                    ignoreUnsafe: false,
                });
'@.Replace("`r`n", "`n")
$oldCreate = @'
        this.engine = await dist_es/* .Engine.createAsync */.N$.createAsync({
            filters: lists,
        });
'@.Replace("`r`n", "`n")
$newCreate = @'
        this.engine = await dist_es/* .Engine.createAsync */.N$.createAsync({
            filters: lists,
        });
        try {
            RulesetsLoaderApi.rulesetsCache?.clear();
            RulesetsLoaderApi.metadataRulesetsCache = {};
            RulesetsLoaderApi.idbChecksumsCache?.clear();
            RulesetsLoaderApi.idbFilterListVersionsCache?.clear();
        } catch (e) {}
'@.Replace("`r`n", "`n")

$oldPostInstall = @'
static async openPostInstallPage() {
        await browser_polyfill_default().tabs.create({
            url: PagesApiCommon.postInstallPageUrl
        });
    }
'@.Replace("`r`n", "`n")
$newPostInstall = @'
static async openPostInstallPage() {}
'@.Replace("`r`n", "`n")

$oldDisabled = @'
            this.loadDisabledStaticRulesets(result);
'@.Replace("`r`n", "`n")
$newDisabled = @'
            // Kestrel: disabled rulesets are loaded lazily only when needed.
'@.Replace("`r`n", "`n")

$oldInit = @'
initWrapper();
/**
 * Initializes background services.
'@.Replace("`r`n", "`n")
$newInit = @'
initWrapper();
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
'@.Replace("`r`n", "`n")

if (([regex]::Matches($bg, [regex]::Escape($oldLoad))).Count -ne 1) {
    throw "AdGuard background.js load pattern not found exactly once"
}
if (([regex]::Matches($bg, [regex]::Escape($oldCreate))).Count -ne 1) {
    throw "AdGuard background.js engine pattern not found exactly once"
}
if (([regex]::Matches($bg, [regex]::Escape($oldPostInstall))).Count -ne 1) {
    throw "AdGuard background.js post-install pattern not found exactly once"
}
if (([regex]::Matches($bg, [regex]::Escape($oldDisabled))).Count -ne 1) {
    throw "AdGuard background.js disabled-rulesets pattern not found exactly once"
}
if (([regex]::Matches($bg, [regex]::Escape($oldInit))).Count -ne 1) {
    throw "AdGuard background.js init pattern not found exactly once"
}
$bg = $bg.Replace($oldLoad, $newLoad).Replace($oldCreate, $newCreate).Replace($oldPostInstall, $newPostInstall).Replace($oldDisabled, $newDisabled).Replace($oldInit, $newInit)
[System.IO.File]::WriteAllText($backgroundPath, $bg, [System.Text.UTF8Encoding]::new($false))

Set-Content -Path $marker -Value $cacheTag -NoNewline
Write-Host "AdGuard Browser Extension $Version ready at $extDir"
