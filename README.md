# Kestrel Browser (C++20 / Chromium)

Браузер на базе **Chromium (CEF — Chromium Embedded Framework)**, полностью написанный на **C++20 + Win32 API** без Electron, Node.js, JavaScript и без тяжёлой оболочки Chrome (`CEF_RUNTIME_STYLE_ALLOY`).

## Что оптимизировано

1. **Лёгкий Alloy WebView вместо полной оболочки Chrome ([kestrel_app.cpp](file:///C:/Users/Artem.DESKTOP-1QP56UT/Desktop/kestrel-browser/src/kestrel_app.cpp), [tab_engine.cpp](file:///C:/Users/Artem.DESKTOP-1QP56UT/Desktop/kestrel-browser/src/tab_engine.cpp))**:
   - Использует `CEF_RUNTIME_STYLE_ALLOY` и дочерние `CefBrowser` окна без сервисов Chrome (Sync, Extensions, Translate, PDF, Spellcheck, BackForwardCache).
   - `--renderer-process-limit=1` + `--process-per-site` объединяют рендеринг, а неактивные вкладки скрываются с `WasHidden(true)` (освобождение GPU tile-памяти) и гибернируются через 60 сек.
2. **Быстрый C++ Win32 UI в стиле Chromium ([browser_window.cpp](file:///C:/Users/Artem.DESKTOP-1QP56UT/Desktop/kestrel-browser/src/browser_window.cpp))**:
   - Округлые вкладки (`#202124` / `#35363a`), pill-омнибокс, кнопки навигации, `Shield: ON/OFF` и живой счётчик RAM/процессов с двойной буферизацией GDI.
3. **Потоковый перехват и очистка HTML в C++ ([html_sanitizer_filter.cpp](file:///C:/Users/Artem.DESKTOP-1QP56UT/Desktop/kestrel-browser/src/html_sanitizer_filter.cpp))**:
   - `HtmlSanitizerFilter` (`CefResponseFilter`) вырезает рекламные/инлайн-трекерные `<script>`, пиксели `1x1`, `prefetch`/`prerender`, cookie-баннеры и внедряет `content-visibility: auto`, `loading="lazy"`, `decoding="async"` до парсинга DOM в Blink.
4. **O(labels) AdBlock + In-Memory LRU-кэш ([adblock_engine.cpp](file:///C:/Users/Artem.DESKTOP-1QP56UT/Desktop/kestrel-browser/src/adblock_engine.cpp), [fast_asset_cache.cpp](file:///C:/Users/Artem.DESKTOP-1QP56UT/Desktop/kestrel-browser/src/fast_asset_cache.cpp), [kestrel_request_handler.cpp](file:///C:/Users/Artem.DESKTOP-1QP56UT/Desktop/kestrel-browser/src/kestrel_request_handler.cpp))**:
   - Отмена рекламных/трекерных запросов до соединения (`RV_CANCEL`) и отдача кэшированных ассетов из RAM.

## Сборка и запуск (Windows x64)

```powershell
powershell -ExecutionPolicy Bypass -File scripts/setup-cef.ps1
```
Из Developer Command Prompt (x64):
```bat
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DUSE_SANDBOX=OFF
cmake --build build --target kestrel
build\kestrel.exe
```
