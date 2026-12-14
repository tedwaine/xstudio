#include "xstudio/core/container_actor.hpp"
#include "xstudio/json_store/json_store_actor.hpp"
#include "xstudio/utility/json_store.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/broadcast/broadcast_actor.hpp"

using namespace xstudio::core;
using namespace xstudio::utility;
using namespace xstudio;

ContainerActor::ContainerActor(
    caf::actor_config &cfg,
    const std::string &type,
    const std::string &name,
    const utility::Uuid &uuid)
    : core::XStudioActor(cfg, name), Container(name, type, uuid) {

    Container::actor_ = this;
}

ContainerActor::ContainerActor(
    caf::actor_config &cfg,
    const std::string &type,
    const JsonStore &jsn)
    : core::XStudioActor(cfg, type), Container(static_cast<utility::JsonStore>(jsn["container"]))
{
    if (!jsn.is_null() && jsn.count("store") && !jsn["store"].is_null()) {

        json_store_ = spawn<json_store::JsonStoreActor>(
            Uuid::generate(),
            static_cast<JsonStore>(jsn["store"]),
            std::chrono::milliseconds(50));
    } else {

        json_store_ = spawn<json_store::JsonStoreActor>(
            Uuid::generate(),
            JsonStore(R"({})"_json),
            std::chrono::milliseconds(50));
    }

    link_to(json_store_);
    Container::actor_ = this;

}

void ContainerActor::on_exit() {
    // Perform any cleanup here
    std::cerr << "EXITING " << Container::serialise().dump(2) << "\n";
    if (playhead_) {
        send_exit(playhead_.actor(), caf::exit_reason::user_shutdown);
    }
    clear_containers();
    XStudioActor::on_exit();
}

caf::message_handler ContainerActor::message_handler() {
    
    event_group_ = spawn<broadcast::BroadcastActor>(this);
    link_to(event_group_);

    if ( Container::type() == "Session" || Container::type() == "Playlist")
        make_child_containers_actor();


    set_data_value(session::nameRole, Container::name());
    set_data_value(session::flagColourRole, Container::flag());
    if (Container::type() != "")
        set_data_value(session::typeRole, Container::type());
    set_data_value(session::uuidRole, Container::uuid());

    std::cerr << Container::serialise().dump(2) << "\n";

    set_data_value(session::errorRole, 0);
    set_data_value(session::actorRole, caf::actor_cast<caf::actor_addr>(this));

    return caf::message_handler({
        [=](name_atom, const std::string &_name) { // make_set_name_handler
            if (_name != Container::name()) {
                set_name(_name);
                mail(event_atom_v, name_atom_v, _name).send(event_group_);
                send_changed();
                set_data_value(session::nameRole, Container::name());                
            }
        },
        [=](name_atom) -> std::string { return Container::name(); }, // make_get_name_handler
        [=](playlist::reflag_container_atom, const std::string &_flag) -> bool {
            if (_flag == Container::flag())
                return false;
            set_flag(_flag);
            set_data_value(session::flagColourRole, Container::flag());
            send_changed();
            return true;
        },
        [=](last_changed_atom) -> time_point {
            return Container::last_changed();
        },                                                       // make_last_changed_getter
        [=](last_changed_atom, const time_point &last_changed) { // make_last_changed_setter
            if (last_changed > Container::last_changed() or last_changed == time_point()) {
                set_last_changed(last_changed);
                mail(event_atom_v, last_changed_atom_v, Container::last_changed())
                    .send(event_group_);
            }
        },
        [=](event_atom,
            last_changed_atom,
            const time_point &last_changed) { // make_last_changed_event_handler
            if (last_changed > Container::last_changed()) {
                set_last_changed(last_changed);
                mail(event_atom_v, last_changed_atom_v, Container::last_changed())
                    .send(event_group_);
            }
        },
        [=](uuid_atom) -> Uuid { return Container::uuid(); },        // make_get_uuid_handler
        [=](type_atom) -> std::string { return Container::type(); }, // make_get_type_handler
        [=](get_event_group_atom) -> caf::actor {
            return event_group_;
        }, // make_get_event_group_handler
        [=](detail_atom) -> ContainerDetail {
            return detail(actor_, event_group_);
        },

        [=](json_store::get_json_atom atom) { return mail(atom).delegate(json_store_); },

        [=](json_store::get_json_atom atom, const std::string &path) {
            return mail(atom, path).delegate(json_store_);
        },

        [=](json_store::set_json_atom atom, const JsonStore &json, const std::string &path) {
            return mail(atom, json, path).delegate(json_store_);
        },

        [=](playlist::get_media_atom) -> result<UuidActorVector> {
            return make_error(xstudio_error::error, "Not implemented");
        },

        [=](playlist::get_container_atom, const Uuid &uuid) -> caf::result<UuidActor> {
            auto found = get_container(uuid);
            if (not found)
                return make_error(xstudio_error::error, "Container not found");
            return found;
        },

        [=](playlist::get_container_atom, const bool) -> std::vector<UuidActor> {
            return containers();
        },

        [=](playlist::get_playhead_atom) -> caf::result<UuidActor> {
            return request_playhead();
        },

        [=](playlist::selection_actor_atom) -> caf::actor { return selection_actor_; },

        [=](utility::serialise_atom) -> utility::JsonStore {
            return utility::JsonStore();
        },

        [=](utility::serialise_atom,
            std::vector<caf::actor> &session_children) -> result<JsonStore> {

            // we need this to re-produce the legacy 'PlaylistTree' json serialisation
            // that stores the order of containers in the session and their flags.
            // It's only necessary for forwards/backwards compatibility with older session formats.
            auto rp = make_response_promise<utility::JsonStore>();

            if (session_children.empty()) {
                rp.deliver(nlohmann::json::array());
                return rp;
            }

            auto auto_responder = utility::AutoResponder<JsonStore>(
                session_children.size(), 
                rp);
            auto_responder.result() = nlohmann::json::array();
            auto_responder.result().get_ref<nlohmann::json::array_t &>().resize(session_children.size());
            for (size_t i = 0; i < session_children.size(); ++i) {
                mail(utility::detail_atom_v).request(session_children[i], infinite).then(
                    [=](const ContainerDetail &detail) mutable {
                        auto_responder.result()[i]["uuid"] = detail.uuid_;
                        auto_responder.result()[i]["value"]["name"] = detail.name_;
                        auto_responder.result()[i]["value"]["type"] = detail.type_;
                        auto_responder.result()[i]["value"]["flag"] = detail.flag_;
                        auto_responder.result()[i]["value"]["uuid"] = detail.uuid_;
                        auto_responder.decrement();
                    },
                    [=](error &err) mutable {
                        // handle error if needed
                        auto_responder.decrement(err);
                    });
            }
            return rp;
        },

        [=](caf::message &msg) {
            std::cerr << "Received unknown message: " << Container::name() << to_string(msg) << std::endl;
        }

    });
}

JsonStore ContainerActor::serialise() {

    JsonStore result = Container::serialise();
    //result["media"] = media_list_node_.serialise();
    
    caf::scoped_actor sys(system());
    try {
        result["store"] = request_receive<JsonStore>(*sys, json_store_, json_store::get_json_atom_v);
    } catch (const std::exception &e) {
        spdlog::error("Exception in serialise: {} - {}", e.what(), Container::name());
    }

    return result;
}

void ContainerActor::insert_container(const UuidActor &playlist, const Uuid &before) {

    auto it = std::find_if(
        child_container_actors_.begin(),
        child_container_actors_.end(),
        [&before](const UuidActor &p) { return p.uuid() == before; });
    if (it != child_container_actors_.end()) {
        child_container_actors_.insert(it, playlist);
    } else {
        child_container_actors_.push_back(playlist);
    }
    link_to(playlist.actor());

    if (child_containers_node_) {
        // we only insert into our child containers actor if we have been initialised,
        // otherwise this step happens at initialisation. This way if we are a playlist
        // that is loading from serialisation, we defer this step until after serialisation is complete.
        // Therefore it happens in one step
        anon_mail(
            utility::add_children_atom_v, playlist, before)
            .send(child_containers_node_);
        send_changed();
    }

}

bool ContainerActor::move_container(const Uuid &uuid, const Uuid &uuid_before) {

    auto p = std::find_if(
        child_container_actors_.begin(),
        child_container_actors_.end(),
        [&uuid](const UuidActor &playlist) { return playlist.uuid() == uuid; });

    if (p != child_container_actors_.end()) {
        auto p_copy = *p;
        child_container_actors_.erase(p);
        auto before_it = std::find_if(
            child_container_actors_.begin(),
            child_container_actors_.end(),
            [&uuid_before](const UuidActor &playlist) { return playlist.uuid() == uuid_before; });
        if (before_it != child_container_actors_.end()) {
            child_container_actors_.insert(before_it, p_copy);
        } else {
            child_container_actors_.push_back(p_copy);
        }

        anon_mail(utility::move_children_atom_v, uuid, uuid_before).send(child_containers_node_);                
        send_changed();
        return true;

    }
    return false;
}

bool ContainerActor::remove_container(const Uuid &uuid) {
    auto it = std::find_if(
        child_container_actors_.begin(),
        child_container_actors_.end(),
        [&uuid](const UuidActor &p) { return p.uuid() == uuid; });
    if (it != child_container_actors_.end()) {
        child_container_actors_.erase(it);
        return true;
    }
    return false;
}

std::vector<caf::actor> ContainerActor::container_actors() const {
    std::vector<caf::actor> result;
    for (const auto &p : child_container_actors_) {
        result.push_back(p.actor());
    }
    return result;
}

UuidActor ContainerActor::get_container(const Uuid &uuid) const {
    auto it = std::find_if(
        child_container_actors_.begin(),
        child_container_actors_.end(),
        [&uuid](const UuidActor &p) { return p.uuid() == uuid; });
    if (it != child_container_actors_.end()) {
        return *it;
    }
    return {};
}

bool ContainerActor::has_container(const utility::Uuid &uuid) const {
    auto it = std::find_if(
        child_container_actors_.begin(),
        child_container_actors_.end(),
        [&uuid](const UuidActor &p) { return p.uuid() == uuid; });
    return it != child_container_actors_.end();
}

void ContainerActor::make_child_containers_actor() {

    const auto child_containers_uuid = utility::Uuid::generate();
    child_containers_node_ = utility::UuidActor(child_containers_uuid, spawn<core::XStudioActor>("ChildContainers", "Child Containers", child_containers_uuid));
    add_child(child_containers_node_);
    link_to(child_containers_node_.actor());

    if (child_container_actors_.size() > 0) {
        anon_mail(utility::add_children_atom_v, child_container_actors_).send(child_containers_node_);
        send_changed();
    }
}
    
utility::UuidList ContainerActor::media() const { 
    utility::UuidList result;
    for (const auto &p : media_) {
        result.push_back(p.uuid());
    }
    return result; 
}

std::vector<caf::actor> ContainerActor::media_actors() const {
    std::vector<caf::actor> result;
    result.reserve(media_.size());
    for (const auto &item : media_) {
        result.push_back(item.actor());
    }
    return result;
}

UuidActor ContainerActor::get_media(const Uuid &uuid) const {
    const auto it = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid](const UuidActor &item) { return item.uuid() == uuid; });
    return it != media_.end() ? *it : UuidActor();
}

void ContainerActor::insert_media(
    const utility::UuidActor &media, const utility::Uuid &uuid_before) {

    if (contains_media(media.uuid())) {
        return;
    }

    auto it = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid_before](const UuidActor &p) { return p.uuid() == uuid_before; });
    if (it != media_.end()) {
        media_.insert(it, media);
    } else {
        media_.push_back(media);
    }
    link_to(media.actor());
    set_data_value(session::mediaCountRole, int(media_.size()));
    if (media_list_node_) {
        anon_mail(utility::add_children_atom_v, media, uuid_before).send(media_list_node_);
    }
}

bool ContainerActor::remove_media(const utility::Uuid &uuid) { 
    auto it = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid](const UuidActor &p) { return p.uuid() == uuid; });
    if (it != media_.end()) {
        const auto removed = *it;
        media_.erase(it);
        unlink_from(removed.actor());
        set_data_value(session::mediaCountRole, int(media_.size()));
        if (media_list_node_) {
            anon_mail(utility::remove_children_atom_v, removed).send(media_list_node_);
        }
        return true;
    }
    return false;
}

void ContainerActor::init_media_list() {

    if (media_list_node_) {
        return;
    }

    const auto uuid = utility::Uuid::generate();
    media_list_node_ = utility::UuidActor(
        uuid, spawn<core::XStudioActor>("MediaList", "Media List", uuid));
    add_child(media_list_node_);
    link_to(media_list_node_.actor());

    if (!media_.empty()) {
        anon_mail(utility::add_children_atom_v, media_).send(media_list_node_);
    }
    set_data_value(session::mediaCountRole, int(media_.size()));
}

caf::result<UuidActor> ContainerActor::request_playhead() {
    if (playhead_) {
        return playhead_;
    }
    if (!playhead_factory_) {
        return make_error(xstudio_error::error, "Playhead management is not configured");
    }

    const auto uuid = utility::Uuid::generate();
    auto actor      = playhead_factory_(
        playhead_name_.empty() ? Container::name() + " Playhead" : playhead_name_, uuid);
    playhead_ = UuidActor(uuid, actor);
    add_child(playhead_);
    link_to(actor);
    set_data_value(session::activePlayheadActorRole, actor);

    monitor(actor, [this, addr = actor.address()](const error &) {
        if (playhead_ && addr == playhead_.actor()) {
            playhead_ = UuidActor();
            mail(utility::event_atom_v, change_atom_v).send(ContainerActor::event_group());
            send_changed();
        }
    });
    send_changed();

    auto rp = make_response_promise<UuidActor>();
    initialise_playhead(playhead_, rp);
    return rp;
}

void ContainerActor::initialise_playhead(
    const UuidActor &playhead, caf::typed_response_promise<UuidActor> rp) {
    mail(module::deserialise_atom_v, playhead_serialisation_)
        .request(playhead.actor(), infinite)
        .then(
            [=](bool) mutable { rp.deliver(playhead_); },
            [=](caf::error &err) mutable {
                log_caf_error(err);
                rp.deliver(playhead_);
            });
}

bool ContainerActor::move_media(const utility::Uuid &uuid, const utility::Uuid &uuid_before) {
    auto it = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid](const UuidActor &p) { return p.uuid() == uuid; });
    if (it == media_.end()) return false;
    UuidActor item = *it;
    media_.erase(it);
    auto it_before = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid_before](const UuidActor &p) { return p.uuid() == uuid_before; });
    if (it_before != media_.end()) {
        media_.insert(it_before, item);
    } else {
        media_.push_back(item);
    }
    return true;
}

bool ContainerActor::swap_media(const utility::Uuid &from, const utility::Uuid &to) {
    auto it_from = std::find_if(
        media_.begin(),
        media_.end(),
        [&from](const UuidActor &p) { return p.uuid() == from; });
    auto it_to = std::find_if(
        media_.begin(),
        media_.end(),
        [&to](const UuidActor &p) { return p.uuid() == to; });
    if (it_from != media_.end() && it_to != media_.end()) {
        std::iter_swap(it_from, it_to);
        return true;
    }
    return false;
}

utility::Uuid ContainerActor::next_media(const utility::Uuid &uuid) { 
    auto it = std::find_if(
        media_.begin(),
        media_.end(),
        [&uuid](const UuidActor &p) { return p.uuid() == uuid; });
    if (it != media_.end() && ++it != media_.end()) {
        return it->uuid();
    }
    return {};
}

[[nodiscard]] utility::UuidVector ContainerActor::media_vector() const { 
    utility::UuidVector result;
    for (const auto &p : media_) {
        result.push_back(p.uuid());
    }
    return result;
}

[[nodiscard]] bool ContainerActor::contains_media(const utility::Uuid &uuid) const {
    return std::any_of(
        media_.begin(),
        media_.end(),
        [&uuid](const UuidActor &p) { return p.uuid() == uuid; });
}
