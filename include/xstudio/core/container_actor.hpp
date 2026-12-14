#pragma once

#include <chrono>

#include <caf/all.hpp>

#include "xstudio/utility/json_store.hpp"
#include "xstudio/utility/container.hpp"
#include "xstudio/core/xstudio_actor.hpp"

namespace xstudio::core {

/*
 * ContainerActor is a base class for session-related actors in XStudio.
 * It extends the XStudioActor class and provides common functionality for
 * managing session objects like Playlists, Subsets, Contact Sheets and Timelines,
 * including a JSON store actor, playhead creation playhead selection actor creation, 
 * media list management
 */
class ContainerActor : public XStudioActor, public utility::Container {

public:

    ContainerActor(caf::actor_config &cfg, const std::string &type, const std::string &name, const utility::Uuid &uuid = utility::Uuid::generate());
    ContainerActor(caf::actor_config &cfg, const std::string &type, const utility::JsonStore &jsn);

    ~ContainerActor() override = default;

    caf::message_handler message_handler() override;

    utility::JsonStore serialise();

    void on_exit() override;

protected:

    /* Child container management - e.g. Subset, Contact Sheet, Timeline that live under Playlists or 
    Playlists that live under the Session*/
    void insert_container(const utility::UuidActor &container, const utility::Uuid &before = utility::Uuid());
    bool move_container(const utility::Uuid &uuid, const utility::Uuid &uuid_before);
    bool remove_container(const utility::Uuid &uuid);
    std::vector<caf::actor> container_actors() const;
    const utility::UuidActorVector &containers() const { return child_container_actors_; }
    utility::UuidActor get_container(const utility::Uuid &uuid) const;
    bool empty() const { return child_container_actors_.empty(); }
    void clear_containers() { child_container_actors_.clear(); }
    bool has_container(const utility::Uuid &uuid) const;

    /* Media management - e.g. media items that live under Playlists, Subsets, Contact Sheets, Timelines etc.*/
    [[nodiscard]] bool no_media() const { return media_.empty(); }
    [[nodiscard]] size_t num_media_items() const { return media_.size(); }
    [[nodiscard]] utility::UuidList media() const;
    void insert_media(const utility::UuidActor &uuid, const utility::Uuid &uuid_before = utility::Uuid());
    bool remove_media(const utility::Uuid &uuid);
    bool move_media(const utility::Uuid &uuid, const utility::Uuid &uuid_before = utility::Uuid());
    bool swap_media(const utility::Uuid &from, const utility::Uuid &to);
    utility::Uuid next_media(const utility::Uuid &uuid);
    [[nodiscard]] utility::UuidVector media_vector() const;
    [[nodiscard]] bool contains_media(const utility::Uuid &uuid) const;
    void clear_media() { media_.clear(); }


private:

    void make_child_containers_actor();

    caf::actor json_store_;
    utility::UuidActorVector child_container_actors_;
    utility::UuidActor child_containers_node_;

    utility::UuidActorVector media_;


};

} // namespace xstudio::core