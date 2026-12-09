#include "xstudio/utility/container.hpp"
namespace u = xstudio::utility;

namespace xstudio {

namespace session {

class MediaContainer : public utility::Container {
  public:
    MediaContainer(
        const std::string name   = "",
        const std::string type   = "",
        const utility::Uuid uuid = utility::Uuid::generate())
        : Container(name, type, uuid) {}

    // note: awkward constructor due to separating container and media list JSON for 
    // backwards compatibility with older JSON structure
    explicit MediaContainer(const utility::JsonStore &jsn)
        : Container(static_cast<utility::JsonStore>(jsn["container"])),
          media_list_(static_cast<utility::JsonStore>(jsn["media"])) { }

    ~MediaContainer() {
        media_list_.clear();
    }

    [[nodiscard]] utility::JsonStore serialise() const override {
        utility::JsonStore jsn;
        jsn["container"] = Container::serialise();
        jsn["media"] = media_list_.serialise();
        return jsn;
    }

    [[nodiscard]] bool empty() const { return media_list_.empty(); }
    [[nodiscard]] size_t num_media_items() const { return media_list_.size(); }

    [[nodiscard]] utility::UuidList media() const { return media_list_.uuids(); }
    void insert_media(
        const utility::Uuid &uuid, const utility::Uuid &uuid_before = utility::Uuid()) {
        media_list_.insert(uuid, uuid_before);
    }
    bool remove_media(const utility::Uuid &uuid) { return media_list_.remove(uuid); }
    bool
    move_media(const utility::Uuid &uuid, const utility::Uuid &uuid_before = utility::Uuid()) {
        return media_list_.move(uuid, uuid_before);
    }
    
    bool swap_media(const utility::Uuid &from, const utility::Uuid &to) {
        return media_list_.swap(from, to);
    }

    utility::Uuid next_media(const utility::Uuid &uuid) { return media_list_.next_uuid(uuid); }

    [[nodiscard]] utility::UuidVector media_vector() const { return media_list_.uuid_vector(); }

    [[nodiscard]] bool contains_media(const utility::Uuid &uuid) const {
        return media_list_.contains(uuid);
    }

    void clear_media() { media_list_.clear(); }

    private:
    utility::UuidListContainer media_list_;

};

} // namespace session
} // namespace xstudio
