#include <string>

#include "include/cef_app.h"
#include "kestrel_app.h"
#include "platform/platform.h"

#ifdef _WIN32

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE /*hPrevInstance*/, LPTSTR /*lpCmdLine*/, int /*nCmdShow*/) {
    kestrel::platform::ConfigureProcess();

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
    settings.chrome_app_icon_id = 1;
    CefString(&settings.user_agent_product) = "Kestrel/1.0.0";
    CefString(&settings.root_cache_path) = kestrel::platform::UserDataDir();

    if (!CefInitialize(main_args, settings, app, nullptr)) {
        return 1;
    }

    CefRunMessageLoop();
    CefShutdown();
    return 0;
}

#else

int main(int argc, char **argv) {
    kestrel::platform::ConfigureProcess();

    CefMainArgs main_args(argc, argv);
    CefRefPtr<kestrel::KestrelApp> app(new kestrel::KestrelApp());

    const int exit_code = CefExecuteProcess(main_args, app, nullptr);
    if (exit_code >= 0) {
        return exit_code;
    }

    CefSettings settings;
    settings.no_sandbox = true;
    settings.multi_threaded_message_loop = false;
    settings.log_severity = LOGSEVERITY_WARNING;
    CefString(&settings.user_agent_product) = "Kestrel/1.0.0";
    CefString(&settings.root_cache_path) = kestrel::platform::UserDataDir();

    if (!CefInitialize(main_args, settings, app, nullptr)) {
        return 1;
    }

    CefRunMessageLoop();
    CefShutdown();
    return 0;
}

#endif
