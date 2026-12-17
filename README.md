# Kestrel Browser (C++20 / Chromium)

A lightweight browser built on **Chromium (CEF — Chromium Embedded Framework)** in **C++20** for **Windows (Win32)** and **Linux (X11)**. Kestrel uses Chromium's full native **Chrome-style UI** (tabs, omnibox, menus, settings, DevTools, task manager) while all visible product names and branding are overridden to **Kestrel**.

## What is included

1. **Chromium's own interface, rebranded to Kestrel**
   - The main window is created with `CEF_RUNTIME_STYLE_CHROME`, giving the real Chromium tab strip, omnibox, toolbar, menus, downloads, settings, and DevTools instead of a custom shell.
   - A `CefResourceBundleHandler` overrides Chromium's visible product strings (`IDS_PRODUCT_NAME`, window title format, about/settings labels, etc.) with **Kestrel**.
   - Window titles use the format `"<page title> - Kestrel"`.
   - The embedded icon (`resources/kestrel.ico`, generated from `resources/kestrel_orig.png`) is configured via `CefSettings.chrome_app_icon_id`, `WM_SETICON`, and an explicit Windows AppUserModelID (`Kestrel.Browser`), so the taskbar shows the Kestrel icon rather than Chromium's.
   - On Linux, `_NET_WM_ICON` and `WM_CLASS` are set on the top-level window from `resources/kestrel.png`; the `.desktop` entry also uses the Kestrel icon and name.

2. **Never opens a new window**
   - `KestrelClient::OnBeforePopup` and `KestrelRequestHandler::OnOpenURLFromTab` intercept `target="_blank"`, `window.open`, middle-click/Ctrl+click, and popup requests and redirect them to a **new tab in the existing window** (via the Chrome UI `IDC_NEW_TAB` command, with a same-tab fallback).
   - Chrome commands that create separate windows (`IDC_NEW_WINDOW`, incognito/isolated windows, move tab to new window, open in Chrome) are disabled and hidden from the app menu.

3. **Built-in filtering and HTML cleaning** ([ublock_engine.cpp](src/ublock/ublock_engine.cpp), [html_sanitizer_filter.cpp](src/html_sanitizer_filter.cpp), [kestrel_request_handler.cpp](src/kestrel_request_handler.cpp), [fast_asset_cache.cpp](src/fast_asset_cache.cpp))
   - uBlock Origin-style filter engine (bundled filter lists in `resources/ublock_filters`).
   - `HtmlSanitizerFilter` streams HTML responses and strips ad/tracker scripts and trackers before Blink parses the DOM.
   - `FastAssetCache` serves cacheable assets from an in-memory LRU cache and cancels blocked requests before connecting.

4. **History, omnibox suggestions, and downloads** are provided by Chromium's Chrome UI/profile, stored under the Kestrel user data directory (`%LOCALAPPDATA%\KestrelBrowser\UserData` on Windows, `~/.local/share/KestrelBrowser/UserData` on Linux).

## Requirements

- **Common:** CMake 3.21+, a C++20 compiler, Ninja (recommended), Git.
- **Windows x64:** Visual Studio 2022 (or Build Tools) with the Desktop C++ workload, or LLVM/clang-cl; PowerShell 7+ optional.
- **Linux x64:** `gcc`/`clang`, `pkg-config`, X11 development headers (`libx11-dev`), gdk-pixbuf development headers (`libgdk-pixbuf-2.0-dev`), `dpkg-deb` (optional for `.deb` packaging).
- CEF binary distribution (downloaded automatically by the setup scripts below; use version 156+ for Chrome style support).

## Build and run — Windows x64

```powershell
# 1. Download the latest stable CEF Windows x64 minimal SDK into third_party/cef
powershell -ExecutionPolicy Bypass -File scripts/setup-cef.ps1

# 2. Configure and build (from an x64 Developer Command Prompt or via scripts/build.ps1)
.\scripts\build.ps1
# or manually:
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DUSE_SANDBOX=OFF
cmake --build build --target kestrel

# 3. Run (an optional URL opens in the first tab)
.\build\kestrel.exe
```

### Windows installer

```powershell
# Stage a clean dist\kestrel\ directory
.\scripts\package-windows.ps1

# Build dist\kestrel-setup.exe with Inno Setup 6 (winget install JRSoftware.InnoSetup)
.\installer\build-installer.ps1
```

Icons (`resources/kestrel.ico`, `resources/kestrel.png`) are generated from `resources/kestrel_orig.png` by `scripts/generate-icons.ps1` (requires Windows PowerShell with `System.Drawing`).

## Build and run — Linux x64

```bash
# 1. Install build dependencies (Debian/Ubuntu)
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build pkg-config \
  libgtk-3-dev libgdk-pixbuf-2.0-dev \
  libx11-dev libxext-dev libxrender-dev libxi-dev libxtst-dev \
  libnss3-dev libatk1.0-dev libatk-bridge2.0-dev libcups2-dev \
  libdrm-dev libxkbcommon-dev libxcomposite-dev libxdamage-dev \
  libxfixes-dev libxrandr-dev libgbm-dev \
  libpango1.0-dev libcairo2-dev libasound2-dev

# 2. Download the latest stable CEF Linux x64 minimal SDK into third_party/cef
chmod +x scripts/setup-cef.sh scripts/package-linux.sh
./scripts/setup-cef.sh

# 3. Configure and build
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DUSE_SANDBOX=OFF
cmake --build build --target kestrel

# 4. Run
./build/kestrel
```

### Linux packaging

```bash
./scripts/package-linux.sh
# Produces dist/kestrel-1.0.0-linux-x64.tar.gz and (if dpkg-deb is installed)
# dist/kestrel_1.0.0_amd64.deb
```

## Continuous integration and releases

`.github/workflows/release.yml` runs on pushes to `main`, on pushes of version tags (`v*`), and manually via `workflow_dispatch`:

- **Windows job:** installs CEF, configures and builds with CMake/Ninja, stages `dist/kestrel`, compiles `dist/kestrel-setup.exe` with Inno Setup, and uploads it as a release artifact.
- **Linux job:** installs X11/gdk-pixbuf dependencies and CEF, builds, runs `scripts/package-linux.sh`, and uploads the `.tar.gz` and `.deb` artifacts.
- **Release job:** for `v*` tags only, creates a GitHub Release and attaches all built packages.

```bash
# Push the code first (this also triggers a build on main),
# then push the version tag to publish the GitHub Release:
git push origin main
git tag v1.0.1
git push origin v1.0.1
```

> If a tag was pushed in the same commit that introduced `.github/workflows/release.yml`, GitHub registers the workflow just after processing the push event and that first tag run may not appear. Push a subsequent commit/tag (or run the workflow via **Actions → Build and Release → Run workflow**).

## Project layout

- `src/` — C++20 browser code (CEF app/client, Chrome-style window setup, request handler, HTML sanitizer, uBlock port, fast asset cache).
- `src/platform/` — platform abstraction (`platform_win32.cpp`, `platform_gtk.cpp` for Windows/Linux window branding, paths, and process helpers).
- `resources/` — original icon (`kestrel_orig.png`), generated `.ico`/`.png`, Windows `.rc`, Linux `.desktop` entry, and bundled filter lists.
- `scripts/` — CEF setup, build, packaging, and icon generation scripts.
- `installer/` — Inno Setup / NSIS installer definitions and the standalone Win32 installer source.
- `.github/workflows/release.yml` — CI/CD build and release pipeline.
