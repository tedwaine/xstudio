#pragma once

#include "xstudio/core/container_actor.hpp"
#include "xstudio/utility/frame_rate.hpp"

namespace xstudio::core {

class MediaContainerActor : public ContainerActor {
  public:
    MediaContainerActor(
        caf::actor_config &cfg,
        const std::string &type,
        const std::string &name,
        const utility::Uuid &uuid = utility::Uuid::generate());
    MediaContainerActor(
        caf::actor_config &cfg, const std::string &type, const utility::JsonStore &jsn);

    ~MediaContainerActor() override;

    caf::message_handler message_handler() override;

  protected:
  
    void on_exit() override;

    utility::JsonStore serialise() override;

    caf::result<caf::message> final_delegate_message_handler(caf::message &msg) override;

    [[nodiscard]] utility::FrameRate default_media_rate() const { return default_media_rate_; }
    [[nodiscard]] bool expanded() const { return expanded_; }
    [[nodiscard]] bool no_media() const { return media_.empty(); }
    [[nodiscard]] size_t num_media_items() const { return media_.size(); }
    [[nodiscard]] utility::UuidList media() const;
    [[nodiscard]] const utility::UuidActorVector &media_items() const { return media_; }
    [[nodiscard]] std::vector<caf::actor> media_actors() const;
    [[nodiscard]] utility::UuidActor get_media(const utility::Uuid &uuid) const;
    void init_media_list();
    const utility::UuidActor &media_list_actor() const { return media_list_node_; }

    void insert_media(
        const utility::UuidActor &media,
        const utility::Uuid &uuid_before = utility::Uuid());

    void insert_media(
        const utility::UuidActorVector &media,
        const utility::Uuid &uuid_before = utility::Uuid());

    void insert_media_and_acquire_media_detail(
        const utility::UuidActorVector &media_actors,
        const utility::Uuid &uuid_before,
        caf::typed_response_promise<utility::UuidActorVector> rp);

    bool remove_media(const utility::Uuid &uuid);
    bool move_media(
        const utility::Uuid &uuid,
        const utility::Uuid &uuid_before = utility::Uuid());
    bool swap_media(const utility::Uuid &from, const utility::Uuid &to);
    utility::Uuid next_media(const utility::Uuid &uuid);
    [[nodiscard]] utility::UuidVector media_vector() const;
    [[nodiscard]] bool contains_media(const utility::Uuid &uuid) const;
    void clear_media() { media_.clear(); }
    void make_playhead_selection(const utility::JsonStore &value = utility::JsonStore());
    void make_playhead(caf::typed_response_promise<utility::UuidActor> rp);
    void set_expanded(const bool expanded) { expanded_ = expanded; }
    void set_default_media_rate(const utility::FrameRate rate) { default_media_rate_ = rate; }

    // override this to get a callback when the playhead has been created
    virtual void playhead_created() {}

    const caf::actor &selection_actor() const { return selection_actor_.actor(); }
    const caf::actor &playhead() const { return playhead_.actor(); }

    utility::UuidActor playhead_;
    utility::JsonStore playhead_serialisation_;
    utility::UuidActor selection_actor_;
    caf::actor change_event_group_;

  private:

    utility::FrameRate default_media_rate_;
    utility::UuidActorVector media_;
    utility::UuidActor media_list_node_;
    caf::actor global_media_loader_;
    bool expanded_ = {false};
};

} // namespace xstudio::core
