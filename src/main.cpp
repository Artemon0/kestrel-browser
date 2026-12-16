#include <windows.h>
#include <shlobj.h>

#include <filesystem>
#include <string>
#include "include/cef_app.h"
#include "kestrel_app.h"

namespace {

std::wstring GetDefaultCachePath() {
  PWSTR local_app_data = nullptr;
  std::wstring base;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local_app_data)) &&
      local_app_data != nullptr) {
    base = local_app_data;
    CoTaskMemFree(local_app_data);
  } else {
    base = L".";
  }
  std::filesystem::path p = std::filesystem::path(base) / L"KestrelBrowser" / L"UserData";
  std::error_code ec;
  std::filesystem::create_directories(p, ec);
  return p.wstring();
}

}  // namespace

int APIENTRY wWinMain(HINSTANCE hInstance,
                      HINSTANCE /*hPrevInstance*/,
                      LPTSTR /*lpCmdLine*/,
                      int /*nCmdShow*/) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

  CefMainArgs main_args(hInstance);
  CefRefPtr<kestrel::KestrelApp> app(new kestrel::KestrelApp());

  const int exit_code = CefExecuteProcess(main_args, app, nullptr);
  if (exit_code >= 0) {
    return exit_code;
  }

  CefSettings settings;
  settings.no_sandbox = true;
  settings.multi_threaded_message_loop = false;
  settings.log_severity = LOGSEVERITY_WARNING;

  const std::wstring cache_path = GetDefaultCachePath();
  CefString(&settings.root_cache_path) = cache_path;

  if (!CefInitialize(main_args, settings, app, nullptr)) {
    return 1;
  }

  CefRunMessageLoop();
  CefShutdown();
  return 0;
}
