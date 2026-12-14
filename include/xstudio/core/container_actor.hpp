#pragma once

#include <chrono>
#include <functional>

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
    [[nodiscard]] const utility::UuidActorVector &media_items() const { return media_; }
    [[nodiscard]] std::vector<caf::actor> media_actors() const;
    [[nodiscard]] utility::UuidActor get_media(const utility::Uuid &uuid) const;
    void init_media_list();
    const utility::UuidActor &media_list_actor() const { return media_list_node_; }
    void insert_media(const utility::UuidActor &uuid, const utility::Uuid &uuid_before = utility::Uuid());
    bool remove_media(const utility::Uuid &uuid);
    bool move_media(const utility::Uuid &uuid, const utility::Uuid &uuid_before = utility::Uuid());
    bool swap_media(const utility::Uuid &from, const utility::Uuid &to);
    utility::Uuid next_media(const utility::Uuid &uuid);
    [[nodiscard]] utility::UuidVector media_vector() const;
    [[nodiscard]] bool contains_media(const utility::Uuid &uuid) const;
    void clear_media() { media_.clear(); }

    template <typename PlayheadActor, typename PlayheadSelectionActor, typename AudioPath>
    void init_playheads(
        const std::string &playhead_name,
        const std::string &selection_name,
        const AudioPath audio_path,
        const utility::JsonStore &selection_state = utility::JsonStore());
    [[nodiscard]] caf::result<utility::UuidActor> request_playhead();
    virtual void initialise_playhead(
        const utility::UuidActor &playhead,
        caf::typed_response_promise<utility::UuidActor> rp);
    void set_playhead_serialisation(const utility::JsonStore &state) {
        playhead_serialisation_ = state;
    }
    const caf::actor &selection_actor() const { return selection_actor_; }

    utility::UuidActor playhead_;
    utility::JsonStore playhead_serialisation_;
    caf::actor selection_actor_;

private:

    void make_child_containers_actor();

    caf::actor json_store_;
    utility::UuidActorVector child_container_actors_;
    utility::UuidActor child_containers_node_;

    utility::UuidActorVector media_;
    utility::UuidActor media_list_node_;
    std::string playhead_name_;
    std::function<caf::actor(const std::string &, const utility::Uuid &)> playhead_factory_;


};

template <typename PlayheadActor, typename PlayheadSelectionActor, typename AudioPath>
void ContainerActor::init_playheads(
    const std::string &playhead_name,
    const std::string &selection_name,
    const AudioPath audio_path,
    const utility::JsonStore &selection_state) {
    playhead_name_ = playhead_name;
    playhead_factory_ = [this, audio_path](
                            const std::string &name, const utility::Uuid &uuid) {
        return spawn<PlayheadActor>(
            name,
            audio_path,
            selection_actor_,
            uuid,
            caf::actor_cast<caf::actor_addr>(this));
    };
    if (selection_actor_) {
        return;
    }

    if (selection_state.is_null()) {
        selection_actor_ = spawn<PlayheadSelectionActor>(
            selection_name, caf::actor_cast<caf::actor>(this));
    } else {
        selection_actor_ = spawn<PlayheadSelectionActor>(
            selection_state, caf::actor_cast<caf::actor>(this));
    }
    link_to(selection_actor_);
    add_child(selection_actor_);
}

} // namespace xstudio::core