#pragma once

#include <cstddef>
#include <cstdint>
#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace kestrel {

    struct CachedAsset {
        std::vector<uint8_t> body;
        std::string mime_type;
        int status_code = 200;
        std::string status_text = "OK";
    };

    class FastAssetCache {
    public:
        explicit FastAssetCache(size_t max_bytes = 64 * 1024 * 1024, size_t max_entry_bytes = 2 * 1024 * 1024);

        std::optional<CachedAsset> Get(const std::string &url);
        void Put(const std::string &url, CachedAsset asset);
        uint64_t Hits() const;

    private:
        struct Entry {
            std::string url;
            CachedAsset asset;
        };

        size_t max_bytes_;
        size_t max_entry_bytes_;
        size_t current_bytes_ = 0;
        uint64_t hits_ = 0;

        mutable std::mutex mutex_;
        std::list<Entry> lru_;
        std::unordered_map<std::string, std::list<Entry>::iterator> index_;
    };

} // namespace kestrel
