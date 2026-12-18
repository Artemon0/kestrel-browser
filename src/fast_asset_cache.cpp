#include "fast_asset_cache.h"

namespace kestrel {

    FastAssetCache::FastAssetCache(size_t max_bytes, size_t max_entry_bytes) :
        max_bytes_(max_bytes), max_entry_bytes_(max_entry_bytes) {}

    std::optional<CachedAsset> FastAssetCache::Get(const std::string &url) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = index_.find(url);
        if (it == index_.end()) {
            return std::nullopt;
        }
        lru_.splice(lru_.begin(), lru_, it->second);
        ++hits_;
        return it->second->asset;
    }

    void FastAssetCache::Put(const std::string &url, CachedAsset asset) {
        if (asset.body.empty() || asset.body.size() > max_entry_bytes_) {
            return;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        if (auto it = index_.find(url); it != index_.end()) {
            current_bytes_ -= it->second->asset.body.size();
            lru_.erase(it->second);
            index_.erase(it);
        }

        const size_t incoming = asset.body.size();
        while (current_bytes_ + incoming > max_bytes_ && !lru_.empty()) {
            const auto &back = lru_.back();
            current_bytes_ -= back.asset.body.size();
            index_.erase(back.url);
            lru_.pop_back();
        }

        lru_.push_front(Entry{url, std::move(asset)});
        index_[url] = lru_.begin();
        current_bytes_ += incoming;
    }

    uint64_t FastAssetCache::Hits() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return hits_;
    }

} // namespace kestrel
