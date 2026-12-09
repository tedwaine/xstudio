// SPDX-License-Identifier: Apache-2.0

#include <caf/scoped_actor.hpp>

#include "xstudio/utility/container.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/logging.hpp"
#include "xstudio/utility/xstudio_actor.hpp"
#include "xstudio/broadcast/broadcast_actor.hpp"

using namespace xstudio;
using namespace xstudio::utility;

std::vector<LegacyContainerRecord>
xstudio::utility::deserialise_legacy_container_order(const JsonStore &jsn) {
    std::vector<LegacyContainerRecord> result;
    if (jsn.is_null())
        return result;

    for (const auto &child : jsn.at("children")) {
        const auto &value = child.at("value");
        const auto type   = value.at("type").get<std::string>();
        if (type == "ContainerGroup") {
            throw std::runtime_error("ContainerGroup is no longer supported");
        }
        if (!child.at("children").empty()) {
            throw std::runtime_error(
                "Nested playlist containers are no longer supported");
        }
        result.push_back(
            LegacyContainerRecord{
                value.at("uuid").get<Uuid>(),
                value.at("name").get<std::string>(),
                type,
                value.value("flag", std::string("#00000000"))});
    }
    return result;
}

JsonStore xstudio::utility::serialise_legacy_container_order(
    const std::string &root_name,
    const std::string &root_type,
    const Uuid &root_uuid,
    const std::vector<LegacyContainerRecord> &children) {
    JsonStore root;
    root["uuid"]   = root_uuid;
    root["value"]  = {{"name", root_name}, {"type", root_type}, {"flag", "#00000000"},
                      {"uuid", root_uuid}};
    root["children"] = JsonStore::array();

    for (const auto &child : children) {
        root["children"].push_back(
            {{"uuid", child.uuid_},
             {"value",
              {{"name", child.name_},
               {"type", child.type_},
               {"flag", child.flag_},
               {"uuid", child.uuid_}}},
             {"children", JsonStore::array()}});
    }
    return root;
}

std::map<std::string, std::pair<Container::SessionObjectFactorySignature, Container::SessionObjectFactorySignature2>> Container::playlist_object_factories;

void Container::register_session_object_factory(const std::string_view object_name, SessionObjectFactorySignature factory, SessionObjectFactorySignature2 factory2) {
    playlist_object_factories[std::string(object_name)] = std::make_pair(factory, factory2);
}

caf::actor Container::create_session_object(
    caf::actor_system &system,
    const std::string &object_type,
    const utility::JsonStore &json,
    const caf::actor &parent) {
    const auto it   = playlist_object_factories.find(object_type);
    if (it != playlist_object_factories.end()) {
        return it->second.first(system, json, parent);
    }
    throw std::runtime_error(fmt::format("No session object factory registered for type: {}", object_type).c_str());
}

caf::actor Container::create_session_object(
    caf::actor_system &system,
    const std::string &object_type,
    const std::string &name,
    const utility::Uuid &uuid,
    const caf::actor &parent) {
    const auto it   = playlist_object_factories.find(object_type);
    if (it != playlist_object_factories.end()) {
        return it->second.second(system, name, uuid, parent);
    }
    throw std::runtime_error(fmt::format("No session object factory registered for type: {}", object_type).c_str());
}

void Container::set_file_version(const std::string &version, const bool warn) {
    semver::version nv(version);
    if (nv > file_version_ and warn)
        spdlog::debug(
            "Deserialising old format {} -> {} {}",
            to_string(file_version_),
            to_string(nv),
            type_);
    file_version_ = std::move(nv);
}

Container::Container(const JsonStore &jsn) : Container(jsn["name"], jsn["type"], jsn["uuid"]) {
    if (jsn.contains("flag"))
        flag_ = jsn.at("flag").get<std::string>();
    if (jsn.count("version"))
        version_ = semver::from_string(static_cast<std::string>(jsn["version"]));
    if (jsn.count("file_version"))
        file_version_ = semver::from_string(static_cast<std::string>(jsn["file_version"]));
}

void Container::deserialise(const utility::JsonStore &jsn) {
    name_    = jsn.at("name");
    type_    = jsn.at("type");
    uuid_    = jsn.at("uuid");
    flag_    = jsn.value("flag", std::string("#00000000"));
    version_ = semver::from_string(PROJECT_VERSION);

    if (jsn.count("version"))
        version_ = semver::from_string(jsn.at("version").get<std::string>());

    if (jsn.count("file_version"))
        file_version_ = semver::from_string(jsn.at("file_version").get<std::string>());

    last_changed_ = utility::clock::now();
}

Container Container::duplicate() const {
    Container result = *this;

    result.set_uuid(Uuid::generate());

    return result;
}

caf::message_handler Container::default_event_handler() {
    return caf::message_handler(
        {[=](utility::event_atom, utility::name_atom, const std::string &) {},
         [=](utility::event_atom, utility::last_changed_atom, const time_point &) {}});
}

caf::message_handler Container::container_message_handler(caf::event_based_actor *act) {
    
    actor_       = act;
    object_actor_ = dynamic_cast<XStudioActor *>(act);
    event_group_ = actor_->spawn<broadcast::BroadcastActor>(actor_);
    actor_->link_to(event_group_);

    if (object_actor_) {
        object_actor_->set_data_value(session::nameRole, name_);
        object_actor_->set_data_value(session::flagColourRole, flag_);
        if (type_ != "")
            object_actor_->set_data_value(session::typeRole, type_);
        object_actor_->set_data_value(session::uuidRole, uuid_);
        object_actor_->set_data_value(session::errorRole, 0);
        object_actor_->set_data_value(session::actorRole, caf::actor_cast<caf::actor_addr>(act));
        
    }   

    return caf::message_handler({
        [=](name_atom, const std::string &name) { // make_set_name_handler
            if (name != name_) {
                name_ = name;
                actor_->mail(event_atom_v, name_atom_v, name).send(event_group_);
                send_changed();
                if (object_actor_) {
                    object_actor_->set_data_value(session::nameRole, name_);
                }
            }
        },
        [=](name_atom) -> std::string { return name_; }, // make_get_name_handler
        [=](playlist::reflag_container_atom, const std::string &flag) -> bool {
            if (flag == flag_)
                return false;
            flag_ = flag;
            if (object_actor_)
                object_actor_->set_data_value(session::flagColourRole, flag_);
            send_changed();
            return true;
        },
        [=](last_changed_atom) -> time_point {
            return last_changed_;
        },                                                       // make_last_changed_getter
        [=](last_changed_atom, const time_point &last_changed) { // make_last_changed_setter
            if (last_changed > last_changed_ or last_changed == time_point()) {
                last_changed_ = last_changed;
                actor_->mail(utility::event_atom_v, last_changed_atom_v, last_changed_)
                    .send(event_group_);
            }
        },
        [=](utility::event_atom,
            last_changed_atom,
            const time_point &last_changed) { // make_last_changed_event_handler
            if (last_changed > last_changed_) {
                last_changed_ = last_changed;
                actor_->mail(utility::event_atom_v, last_changed_atom_v, last_changed_)
                    .send(event_group_);
            }
        },
        [=](uuid_atom) -> Uuid { return uuid_; },        // make_get_uuid_handler
        [=](type_atom) -> std::string { return type_; }, // make_get_type_handler
        [=](get_event_group_atom) -> caf::actor {
            return event_group_;
        }, // make_get_event_group_handler
        [=](detail_atom) -> ContainerDetail {
            return detail(actor_, event_group_);
        }
    });
}


JsonStore Container::serialise() const {
    utility::JsonStore jsn;
    jsn["name"]         = name_;
    jsn["type"]         = type_;
    jsn["uuid"]         = uuid_;
    jsn["version"]      = to_string(version_);
    jsn["file_version"] = to_string(file_version_);
    return jsn;
}



