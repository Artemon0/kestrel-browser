#include "adguard_extension.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "platform/platform.h"

namespace kestrel {
    namespace {

#ifdef _WIN32
        std::filesystem::path PathFromUtf8(const std::string &utf8) { return {platform::Widen(utf8)}; }

        std::string PathToUtf8(const std::filesystem::path &path) { return platform::Narrow(path.wstring()); }
#else
        std::filesystem::path PathFromUtf8(const std::string &utf8) { return std::filesystem::path(utf8); }

        std::string PathToUtf8(const std::filesystem::path &path) { return path.string(); }
#endif

        std::string ReadSmallFile(const std::filesystem::path &path) {
            std::ifstream in(path, std::ios::binary);
            if (!in.is_open()) return {};
            return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        }

        // Extracts the top-level "version" string from manifest.json.
        std::string ExtractManifestVersion(const std::string &manifest) {
            const size_t key = manifest.find("\"version\"");
            if (key == std::string::npos) return {};
            const size_t colon = manifest.find(':', key + 9);
            if (colon == std::string::npos) return {};
            const size_t first_quote = manifest.find('"', colon + 1);
            if (first_quote == std::string::npos) return {};
            const size_t second_quote = manifest.find('"', first_quote + 1);
            if (second_quote == std::string::npos) return {};
            return manifest.substr(first_quote + 1, second_quote - first_quote - 1);
        }

    } // namespace

    std::string PrepareBundledAdGuardExtension() {
        const std::string source_utf8 = platform::AdGuardExtensionSourceDir();
        if (source_utf8.empty()) return {};

        const std::filesystem::path source = PathFromUtf8(source_utf8);
        const std::string source_manifest = ReadSmallFile(source / "manifest.json");
        if (source_manifest.empty()) return {};
        const std::string version = ExtractManifestVersion(source_manifest);
        if (version.empty()) return {};

        const std::filesystem::path destination = PathFromUtf8(platform::UserDataDir()) / "AdGuardExtension";
        const std::filesystem::path marker = destination / ".kestrel-version";
        const std::string cache_tag = version + "-kestrel6";

        std::error_code ec;
        bool up_to_date = false;
        if (std::filesystem::is_regular_file(destination / "manifest.json", ec)) {
            if (ReadSmallFile(marker) == cache_tag) {
                up_to_date = true;
            }
        }

        if (!up_to_date) {
            std::filesystem::remove_all(destination, ec);
            ec.clear();
            std::filesystem::create_directories(destination.parent_path(), ec);
            if (ec) return {};

            const auto options =
                    std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing;
            std::filesystem::copy(source, destination, options, ec);
            if (ec) {
                std::filesystem::remove_all(destination, ec);
                return {};
            }

            if (std::ofstream out(marker, std::ios::binary | std::ios::trunc); out.is_open()) {
                out << cache_tag;
            }
        }

        return PathToUtf8(std::filesystem::absolute(destination, ec));
    }

} // namespace kestrel
