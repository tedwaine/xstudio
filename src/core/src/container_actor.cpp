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
    // FIXME - do we always need a json_store_ for every container?
    json_store_ = spawn<json_store::JsonStoreActor>(
        Uuid::generate(),
        JsonStore(R"({})"_json),
        std::chrono::milliseconds(50));
    link_to(json_store_);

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
    clear_containers();
    XStudioActor::on_exit();
}

caf::message_handler ContainerActor::message_handler() {
    
    event_group_ = spawn<broadcast::BroadcastActor>(this);
    link_to(event_group_);

    if ( Container::type() == "Session" || Container::type() == "Playlist")
        make_child_containers_actor();

    set_ui_role_data(session::nameRole, Container::name());
    set_ui_role_data(session::flagColourRole, Container::flag());
    if (Container::type() != "")
        set_ui_role_data(session::typeRole, Container::type());
    set_ui_role_data(session::uuidRole, Container::uuid());

    std::cerr << Container::serialise().dump(2) << "\n";

    set_ui_role_data(session::errorRole, 0);
    set_ui_role_data(session::actorRole, caf::actor_cast<caf::actor_addr>(this));

    return caf::message_handler({
        [=](name_atom, const std::string &_name) { // make_set_name_handler
            if (_name != Container::name()) {
                set_name(_name);
                mail(event_atom_v, name_atom_v, _name).send(event_group_);
                send_changed();
                set_ui_role_data(session::nameRole, Container::name());                
            }
        },
        [=](name_atom) -> std::string { return Container::name(); }, // make_get_name_handler
        [=](playlist::reflag_container_atom, const std::string &_flag) -> bool {
            if (_flag == Container::flag())
                return false;
            set_flag(_flag);
            set_ui_role_data(session::flagColourRole, Container::flag());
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

        [=](playlist::get_container_atom, const Uuid &uuid) -> caf::result<UuidActor> {
            auto found = get_container(uuid);
            if (not found)
                return make_error(xstudio_error::error, "Container not found");
            return found;
        },

        [=](playlist::get_container_atom, const bool) -> std::vector<UuidActor> {
            return containers();
        },

        [=](playlist::reflag_container_atom, const std::string &flag, const Uuid &uuid) {
        },

        [=](utility::serialise_atom) -> utility::JsonStore {
            return utility::JsonStore();
        },

        [=](utility::serialise_atom, utility::serialise_atom) -> result<JsonStore> {

            // special message handler

            // we need this to re-produce the legacy 'PlaylistTree' json serialisation
            // that stores the order of containers in the session and their flags.
            // It's only necessary for forwards/backwards compatibility with older session formats.
            auto rp = make_response_promise<utility::JsonStore>();

            auto auto_responder = utility::AutoResponder<JsonStore>(
                container_actors().size(), 
                rp);

            auto_responder.result()["children"] = nlohmann::json::array();
            auto_responder.result()["uuid"] = Container::uuid();
            auto_responder.result()["value"]["uuid"] = Container::uuid();
            auto_responder.result()["value"]["name"] = Container::name();
            auto_responder.result()["value"]["flag"] = Container::flag();
            auto_responder.result()["value"]["type"] = Container::type();

            auto_responder.result()["children"].get_ref<nlohmann::json::array_t &>().resize(container_actors().size());
            for (size_t i = 0; i < container_actors().size(); ++i) {
                mail(utility::detail_atom_v).request(container_actors()[i], infinite).then(
                    [=](const ContainerDetail &detail) mutable {
                        auto_responder.result()["children"][i]["uuid"] = detail.uuid_;
                        auto_responder.result()["children"][i]["value"]["name"] = detail.name_;
                        auto_responder.result()["children"][i]["value"]["type"] = detail.type_;
                        auto_responder.result()["children"][i]["value"]["flag"] = detail.flag_;
                        auto_responder.result()["children"][i]["value"]["uuid"] = detail.uuid_;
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

    JsonStore result;
    result["base"]["container"] = Container::serialise();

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
        auto target = *it;
        unlink_from(target.actor());
        send_exit(target.actor(), caf::exit_reason::user_shutdown);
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
    
bool ContainerActor::ui_request_to_set_role_data(const int key, const utility::AnyPtr &value) {

    if (key == session::flagColourRole) {

        // TODO: ditch reflag_container_atom_v and handle flag setting differently
        if (value && value->type() == typeid(std::string)) {
            auto _flag = std::any_cast<const std::string &>(*value);
            // Handle the flag value as needed
            if (_flag == Container::flag())
                return false;
            set_flag(_flag);
            set_ui_role_data(session::flagColourRole, Container::flag());
            send_changed();
            return true;
        }

    } else if (key == session::nameRole) {

        if (value && value->type() == typeid(std::string)) {
            auto _name = std::any_cast<const std::string &>(*value);
            if (_name != Container::name()) {
                set_name(_name);
                mail(event_atom_v, name_atom_v, _name).send(event_group_);
                send_changed();
                set_ui_role_data(session::nameRole, Container::name());                
                return true;
            }
        }
    }
    return XStudioActor::ui_request_to_set_role_data(key, value);

}

