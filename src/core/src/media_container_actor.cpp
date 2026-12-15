#include "xstudio/core/media_container_actor.hpp"

using namespace xstudio;
using namespace xstudio::core;
using namespace xstudio::utility;

MediaContainerActor::MediaContainerActor(
    caf::actor_config &cfg,
    const std::string &type,
    const std::string &name,
    const utility::Uuid &uuid)
    : ContainerActor(cfg, type, name, uuid) {}

MediaContainerActor::MediaContainerActor(
    caf::actor_config &cfg, const std::string &type, const JsonStore &jsn)
    : ContainerActor(cfg, type, jsn) {}

caf::message_handler MediaContainerActor::message_handler() {
    return caf::message_handler({
        [=](playlist::get_media_atom) -> result<UuidActorVector> {
            return make_error(xstudio_error::error, "Not implemented");
        },
        [=](playlist::get_playhead_atom) -> UuidActor {

            if (playhead_)
                return playhead_;

            auto uuid = utility::Uuid::generate();
            playhead_ = Utility::UuidActor(
                uuid,
                Container::create_session_object(
                    "Playhead",
                    Container::name() + " Playhead",
                    uuid,
                    caf::actor_cast<caf::actor>(this)
                ));
            auto rp = make_response_promise<UuidActor>();
            mail(module::deserialise_atom_v, playhead_serialisation_)
                .request(playhead.actor(), infinite)
                .then(
                    [=](bool) mutable { 
                        playhead_created();
                        rp.deliver(playhead_); 
                    },
                    [=](caf::error &err) mutable {
                        playhead_created();
                        log_caf_error(err);
                        rp.deliver(playhead_);
                    });
            
            return rp;
        }
    }).or_else(ContainerActor::message_handler());
}

UuidList MediaContainerActor::media() const {
    UuidList result;
    for (const auto &item : media_) {
        result.push_back(item.uuid());
    }
    return result;
}

std::vector<caf::actor> MediaContainerActor::media_actors() const {
    std::vector<caf::actor> result;
    result.reserve(media_.size());
    for (const auto &item : media_) {
        result.push_back(item.actor());
    }
    return result;
}

UuidActor MediaContainerActor::get_media(const Uuid &uuid) const {
    const auto it = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid](const UuidActor &item) { return item.uuid() == uuid; });
    return it != media_.end() ? *it : UuidActor();
}

void MediaContainerActor::insert_media(
    const UuidActor &media, const Uuid &uuid_before) {
    if (contains_media(media.uuid())) {
        return;
    }

    auto it = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid_before](const UuidActor &item) { return item.uuid() == uuid_before; });
    if (it != media_.end()) {
        media_.insert(it, media);
    } else {
        media_.push_back(media);
    }
    set_data_value(session::mediaCountRole, int(media_.size()));
    if (media_list_node_) {
        anon_mail(utility::add_children_atom_v, media, uuid_before).send(media_list_node_);
    }
}

bool MediaContainerActor::remove_media(const Uuid &uuid) {
    auto it = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid](const UuidActor &item) { return item.uuid() == uuid; });
    if (it != media_.end()) {
        const auto removed = *it;
        media_.erase(it);
        set_data_value(session::mediaCountRole, int(media_.size()));
        if (media_list_node_) {
            anon_mail(utility::remove_children_atom_v, removed).send(media_list_node_);
        }
        return true;
    }
    return false;
}

void MediaContainerActor::init_media_list() {
    if (media_list_node_) {
        return;
    }

    const auto uuid = utility::Uuid::generate();
    media_list_node_ =
        UuidActor(uuid, spawn<XStudioActor>("MediaList", "Media List", uuid));
    add_child(media_list_node_);
    link_to(media_list_node_.actor());

    if (!media_.empty()) {
        anon_mail(utility::add_children_atom_v, media_).send(media_list_node_);
    }
    set_data_value(session::mediaCountRole, int(media_.size()));
}

bool MediaContainerActor::move_media(const Uuid &uuid, const Uuid &uuid_before) {
    auto it = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid](const UuidActor &item) { return item.uuid() == uuid; });
    if (it == media_.end()) {
        return false;
    }

    UuidActor item = *it;
    media_.erase(it);
    auto it_before = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid_before](const UuidActor &candidate) {
            return candidate.uuid() == uuid_before;
        });
    if (it_before != media_.end()) {
        media_.insert(it_before, item);
    } else {
        media_.push_back(item);
    }

    anon_mail(utility::move_children_atom_v, uuid, uuid_before).send(media_list_node_);
    ContainerActor::send_changed();

    return true;
}

bool MediaContainerActor::swap_media(const Uuid &from, const Uuid &to) {
    auto from_it = std::find_if(
        media_.begin(),
        media_.end(),
        [&from](const UuidActor &item) { return item.uuid() == from; });
    auto to_it = std::find_if(
        media_.begin(),
        media_.end(),
        [&to](const UuidActor &item) { return item.uuid() == to; });
    if (from_it != media_.end() && to_it != media_.end()) {
        std::iter_swap(from_it, to_it);
        return true;
    }
    return false;
}

Uuid MediaContainerActor::next_media(const Uuid &uuid) {
    auto it = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid](const UuidActor &item) { return item.uuid() == uuid; });
    if (it != media_.end() && ++it != media_.end()) {
        return it->uuid();
    }
    return {};
}

UuidVector MediaContainerActor::media_vector() const {
    UuidVector result;
    for (const auto &item : media_) {
        result.push_back(item.uuid());
    }
    return result;
}

bool MediaContainerActor::contains_media(const Uuid &uuid) const {
    return std::any_of(
        media_.begin(),
        media_.end(),
        [&uuid](const UuidActor &item) { return item.uuid() == uuid; });
}

void MediaContainerActor::make_playhead_selection(const utility::JsonStore &value) {
    // Implementation for creating a playhead selection from the JSON store
    if (selection_actor_) return;

    selection_actor_ = spawn<playhead::PlayheadSelectionActor>(
        value, caf::actor_cast<caf::actor>(this));
    link_to(selection_actor_);
    add_child(selection_actor_);
}

