#pragma once

#include "xstudio/utility/container.hpp"

namespace xstudio {

namespace utility {

class MediaContainer : public Container {
  public:
    MediaContainer(
        const std::string name   = "",
        const std::string type   = "",
        const Uuid uuid = Uuid::generate())
        : Container(name, type, uuid) {}

    // note: awkward constructor due to separating container and media list JSON for 
    // backwards compatibility with older JSON structure
    explicit MediaContainer(const JsonStore &jsn);

    ~MediaContainer() {
        media_list_.clear();
    }

    [[nodiscard]] JsonStore serialise() const override {
        JsonStore jsn;
        jsn["container"] = Container::serialise();
        jsn["media"] = media_list_.serialise();
        return jsn;
    }

    [[nodiscard]] bool empty() const { return media_list_.empty(); }
    [[nodiscard]] size_t num_media_items() const { return media_list_.size(); }

    [[nodiscard]] UuidList media() const { return media_list_.uuids(); }
    void insert_media(
        const Uuid &uuid, const Uuid &uuid_before = Uuid()) {
        media_list_.insert(uuid, uuid_before);
    }
    bool remove_media(const Uuid &uuid) { return media_list_.remove(uuid); }
    bool
    move_media(const Uuid &uuid, const Uuid &uuid_before = Uuid()) {
        return media_list_.move(uuid, uuid_before);
    }
    
    bool swap_media(const Uuid &from, const Uuid &to) {
        return media_list_.swap(from, to);
    }

    Uuid next_media(const Uuid &uuid) { return media_list_.next_uuid(uuid); }

    [[nodiscard]] UuidVector media_vector() const { return media_list_.uuid_vector(); }

    [[nodiscard]] bool contains_media(const Uuid &uuid) const {
        return media_list_.contains(uuid);
    }

    void clear_media() { media_list_.clear(); }

    private:
    UuidListContainer media_list_;

};

} // namespace utility
} // namespace xstudio
