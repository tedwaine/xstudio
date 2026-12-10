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
    : core::XStudioActor(cfg, name), MediaContainer(name, type, uuid) {

    Container::actor_ = this;
}

ContainerActor::ContainerActor(
    caf::actor_config &cfg,
    const std::string &type,
    const JsonStore &jsn)
    : core::XStudioActor(cfg, type), MediaContainer(jsn)
{
    std::cerr << "ContainerActor JSON: " << jsn.dump(2) << std::endl;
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
}

caf::message_handler ContainerActor::message_handler() {
    
    event_group_ = spawn<broadcast::BroadcastActor>(this);
    link_to(event_group_);

    set_data_value(session::nameRole, Container::name());
    set_data_value(session::flagColourRole, Container::flag());
    if (Container::type() != "")
        set_data_value(session::typeRole, Container::type());
    set_data_value(session::uuidRole, Container::uuid());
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
        }

    });
}

JsonStore ContainerActor::serialise() {

    JsonStore result;
    caf::scoped_actor sys(system());
    try {
        result["store"] = request_receive<JsonStore>(*sys, json_store_, json_store::get_json_atom_v);
    } catch (const std::exception &e) {
        spdlog::error("Exception in serialise: {}", e.what());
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
