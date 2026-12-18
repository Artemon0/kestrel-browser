#pragma once

#include <string>

namespace kestrel {

    // Copies the bundled AdGuard Browser Extension into a writable per-user
    // directory (Chromium needs to write generated declarativeNetRequest indexes
    // next to the unpacked extension) and returns the absolute path suitable for
    // the --load-extension command line switch. Returns an empty string when the
    // bundled extension cannot be found or copied.
    std::string PrepareBundledAdGuardExtension();

} // namespace kestrel
