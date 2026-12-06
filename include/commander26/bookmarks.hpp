#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace commander26 {

struct Bookmark {
    std::string name;
    std::filesystem::path path;
};

class BookmarkStore {
public:
    explicit BookmarkStore(std::filesystem::path storage_file = default_storage_path());

    static std::filesystem::path default_storage_path();

    const std::filesystem::path& storage_path() const noexcept { return storage_file_; }
    const std::vector<Bookmark>& items() const noexcept { return items_; }

    bool load(std::string* error_out = nullptr);
    bool save(std::string* error_out = nullptr) const;

    bool add_or_update(std::string name, std::filesystem::path path);
    bool remove(std::string_view name);
    std::optional<Bookmark> find(std::string_view name) const;
    void clear() noexcept { items_.clear(); }

private:
    std::filesystem::path storage_file_;
    std::vector<Bookmark> items_;
};

} // namespace commander26
