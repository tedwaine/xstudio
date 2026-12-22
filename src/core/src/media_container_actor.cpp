#include "xstudio/core/media_container_actor.hpp"
#include "xstudio/broadcast/broadcast_actor.hpp"
#include "xstudio/utility/helpers.hpp"
#include <caf/actor_registry.hpp>

using namespace xstudio;
using namespace xstudio::core;
using namespace xstudio::utility;

MediaContainerActor::MediaContainerActor(
    caf::actor_config &cfg,
    const std::string &type,
    const std::string &name,
    const utility::Uuid &uuid)
    : ContainerActor(cfg, type, name, uuid) 
{
    make_playhead_selection();
}

MediaContainerActor::MediaContainerActor(
    caf::actor_config &cfg, const std::string &type, const JsonStore &jsn)
    : ContainerActor(cfg, type, JsonStore(jsn.at("base"))) 
{
    if (jsn.contains("playhead")) {
        playhead_serialisation_ = jsn["playhead"];
    }

    set_default_media_rate(jsn["base"].value("media_rate", utility::FrameRate(timebase::k_flicks_24fps)));
    set_expanded(jsn["base"].value("expanded", false));

    JsonStore selection_serialisation;
    if (jsn.contains("selection_actor")) {
        selection_serialisation = jsn["selection_actor"];
    } else if (jsn.contains("actors") && jsn["actors"].is_object()) {
        for (const auto &actor : jsn["actors"]) {
            if (actor.contains("base") &&
                actor["base"].contains("container") &&
                actor["base"]["container"].value("type", std::string()) ==
                    "PlayheadSelection") {
                selection_serialisation = actor;
                break;
            }
        }
    }
    make_playhead_selection(selection_serialisation);
}

MediaContainerActor::~MediaContainerActor() {
}

void MediaContainerActor::on_exit() {
    // selection actor holds a reference to us, so we erase it to break the cycle.
    selection_actor_ = UuidActor();
    playhead_ = UuidActor();
    global_media_loader_ = caf::actor();
    ContainerActor::on_exit();
}

caf::message_handler MediaContainerActor::message_handler() {

    return caf::message_handler({
        [=](playlist::get_media_atom) -> result<UuidActorVector> {
            return make_error(xstudio_error::error, "Not implemented");
        },

        [=](playlist::selection_actor_atom) -> caf::actor { return selection_actor_.actor(); },

        [=](playlist::get_change_event_group_atom) -> caf::actor { return change_event_group_; },

        [=](playlist::get_playhead_atom) -> result<UuidActor> {

            if (playhead_)
                return playhead_;

            auto rp = make_response_promise<UuidActor>();
            make_playhead(rp);
            return rp;

        },

        /*Note - most 'add_media_atom' messages are handled by the global MediaLoaderActor
        to which we delegate the actual media creation and directory scanning etc. It then
        calls back to us with the actual media to add in these handlers immediately below. */

        [=](playlist::add_media_atom,
            const UuidActor &media_actor,
            const utility::Uuid &uuid_before) {
            // delegate to the message handler below
            return mail(playlist::add_media_atom_v, UuidActorVector({media_actor}), uuid_before).delegate(as_actor());
        },

        [=](playlist::add_media_atom,
            const UuidActorVector &media_actors,
            const utility::Uuid &uuid_before) -> result<UuidActorVector> {

            // something external is adding media actors to this container, so we 
            // add them and ensure that the media detail has been acquired before
            // returning a response to the caller. This allows an external data source
            // that is loading large playlists, for example, to ensure all media details are available before proceeding.
            auto rp = make_response_promise<UuidActorVector>();
            insert_media_and_acquire_media_detail(media_actors, uuid_before, rp);
            return rp;

        },

        [=](playlist::move_media_atom atom, const Uuid &uuid, const Uuid &uuid_before) {
            return mail(atom, utility::UuidVector({uuid}), uuid_before)
                .delegate(actor_cast<caf::actor>(this));
        },

        [=](playlist::move_media_atom atom,
            const UuidList &media_uuids,
            const Uuid &uuid_before) {
            return mail(
                       atom,
                       utility::UuidVector(media_uuids.begin(), media_uuids.end()),
                       uuid_before)
                .delegate(actor_cast<caf::actor>(this));
        },

        [=](playlist::move_media_atom,
            const UuidVector &media_uuids,
            const Uuid &uuid_before) -> bool {
            bool result = false;
            for (auto uuid : media_uuids) {
                result |= MediaContainerActor::move_media(uuid, uuid_before);
            }
            return result;
        },

        [=](session::media_rate_atom) -> FrameRate { return MediaContainerActor::default_media_rate(); },

        // ignore child events..
        [=](session::media_rate_atom, const FrameRate &rate) {
            MediaContainerActor::set_default_media_rate(rate);
            ContainerActor::send_changed();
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
    set_ui_role_data(session::mediaCountRole, int(media_.size()));
    if (media_list_node_) {
        anon_mail(utility::add_children_atom_v, media, uuid_before).send(media_list_node_);
    }
}

void MediaContainerActor::insert_media(
    const UuidActorVector &media, const Uuid &uuid_before) {

    UuidActorVector new_children;
    for (const auto &m : media) {
        if (contains_media(m.uuid())) {
            continue;
        }
        auto it = std::find_if(
            media_.begin(),
            media_.end(),
            [&uuid_before](const UuidActor &item) { return item.uuid() == uuid_before; });
        if (it != media_.end()) {
            media_.insert(it, m);
        } else {
            media_.push_back(m);
        }
        new_children.push_back(m);
    }

    if (!new_children.empty() && media_list_node_) {
        anon_mail(utility::add_children_atom_v, new_children, uuid_before).send(media_list_node_);
        set_ui_role_data(session::mediaCountRole, int(media_.size()));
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
        set_ui_role_data(session::mediaCountRole, int(media_.size()));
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
    set_ui_role_data(session::mediaCountRole, int(media_.size()));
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

    if (selection_actor_) {
        return;
    }

    global_media_loader_ = system().registry().template get<caf::actor>(media_loader_registry);

    Uuid selection_uuid;
    if (value.is_null()) {
        selection_uuid = utility::Uuid::generate();
        selection_actor_ = utility::UuidActor(
            selection_uuid,
            Container::create_session_object(
                system(),
                "PlayheadSelection",
                Container::name() + " PlayheadSelection",
                selection_uuid,
                as_actor()
            )
        );
    } else {
        selection_uuid = value.at("base").at("container").at("uuid").get<Uuid>();
        selection_actor_ = utility::UuidActor(
            selection_uuid,
            Container::create_session_object(
            system(),
            "PlayheadSelection",
            value,
            as_actor()
            )
        );
    }

    link_to(selection_actor_.actor());
    add_child(selection_actor_);

    if (!change_event_group_) {
        change_event_group_ = spawn<broadcast::BroadcastActor>(this);
        link_to(change_event_group_);
    }
}

JsonStore MediaContainerActor::serialise() {

    JsonStore result = ContainerActor::serialise();

    caf::scoped_actor sys(system());
    // Playhead is constructed lazily, so it may not exist yet. We store the 
    // playhead serialisation when this object is de-serialised so it can 
    // be preserved.
    if (playhead_) {
        try {
            result["playhead"] = utility::request_receive<JsonStore>(*sys, playhead_, utility::serialise_atom_v);
        } catch (const std::exception &e) {
            spdlog::error("Exception in serialise: {} - {}", e.what(), Container::name());
        }
    } else if (!playhead_serialisation_.is_null()) {
        result["playhead"] = playhead_serialisation_;
    }

    result["base"]["media"] = media_vector();
    result["base"]["media_rate"] = default_media_rate();
    if (expanded()) {
        result["base"]["expanded"] = true;
    }

    // this is only required for backwards compatibility with older version of xstudio
    result["base"]["playhead_rate"] = timebase::k_flicks_24fps; 

    
    result["actors"] = {};

    try {
        // ANother awkward legacy - inconsistent storage of selection actor depending on type
        if (type() == "Playlist") {
            result["actors"][to_string(selection_actor_.uuid())] = utility::request_receive<JsonStore>(*sys, selection_actor_, utility::serialise_atom_v);
        } else {
            result["selection_actor"] = utility::request_receive<JsonStore>(*sys, selection_actor_, utility::serialise_atom_v);
        }
    } catch (const std::exception &e) {
        spdlog::error("Exception in serialise: {} - {}", e.what(), Container::name());
    }

    return result;
}

void MediaContainerActor::make_playhead(caf::typed_response_promise<UuidActor> rp) {

    if (playhead_) {
        rp.deliver(playhead_);
        return;
    }

    auto uuid = utility::Uuid::generate();
    playhead_ = utility::UuidActor(
        uuid,
        Container::create_session_object(
            system(),
            "Playhead",
            Container::name() + " Playhead",
            uuid,
            selection_actor_
        ));
    set_ui_role_data(session::activePlayheadActorRole, playhead_.actor());
    link_to(playhead_.actor());

    if (playhead_serialisation_.is_null()) {

        playhead_created();
        rp.deliver(playhead_);

    } else {

        mail(module::deserialise_atom_v, playhead_serialisation_)
            .request(playhead_, infinite)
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
    }
}

void MediaContainerActor::insert_media_and_acquire_media_detail(
    const UuidActorVector &ma,
    const utility::Uuid &uuid_before,
    caf::typed_response_promise<UuidActorVector> rp) 
{

    // before we can add media actors, we have to make sure the detail has been acquired
    // so that the duration of the media is known. This is because the playhead will
    // update and build a timeline as soon as the playlist notifies of change, so the
    // duration and frame rate must be known up-front
    UuidActorVector media_actors;
    for (const auto &media : ma) {
        if (!contains_media(media.uuid())) {
            media_actors.push_back(media);
        }
    }
    if (media_actors.empty()) {
        rp.deliver(media_actors);
        return;
    }

    auto auto_responder = AutoResponder<UuidActorVector>(media_actors.size(), rp);
    auto_responder.result() = media_actors;

    MediaContainerActor::insert_media(media_actors, uuid_before);

    // async caf system means we reverse iterate through our list and use 'await' so
    // that we are guaranteed to add them (in the innermost request response) in the
    // correct order
    for (auto i : media_actors) {
        mail(media::acquire_media_detail_atom_v, default_media_rate())
            .request(i.actor(), infinite)
            .then(

                [=](const bool) mutable {
                    mail(media_hook::get_media_hook_atom_v)
                        .request(i.actor(), infinite)
                        .then(
                            [=](bool) mutable {
                                auto_responder.decrement();                                
                            },
                            [=](error &err) mutable {
                                log_caf_error(err);
                                auto_responder.decrement();
                            });
                },
                [=](error &err) mutable {
                    log_caf_error(err);
                    auto_responder.decrement();
                    // rp.deliver(std::move(err));
                });
    }
}

caf::result<caf::message> MediaContainerActor::final_delegate_message_handler(caf::message &msg) {

    // we end up here if a message has not been handled by our own message handler above nor the
    // base classes ContainerActor and XStudioActor. This is the final delegate for unhandled messages.

    // Most 'add_media_atom' messages pass through to here. We forward to the global media loader actor
    // which handles recursive folder scanning and so-on for media files. The global media loader
    // actually spawns MediaActor instances for the media files it discovers, then sends an 
    // add_media_atom message back to us which is handled in our normal message handler above.

    if (!msg.empty() && msg.match_element<playlist::add_media_atom>(0)) {
        // determine if the message has a default frame rate for the media. If not, add
        // frame rate into the message. We also add ourselves (the actor) into the message so the global media loader knows who to 
        // add the media to.
        bool has_frame_rate = false;
        for (size_t i = 0; i < msg.size(); ++i) {
            if (msg.match_element<utility::FrameRate>(i)) { 
                has_frame_rate = true; 
                break;
            }
        }
        if (has_frame_rate)
            return mail(caf::message::concat(msg, caf::make_message(as_actor()))).delegate(global_media_loader_);
        else
            return mail(caf::message::concat(msg, caf::make_message(default_media_rate(), as_actor()))).delegate(global_media_loader_);
    }
    return caf::make_error(caf::sec::unexpected_message);

}
    