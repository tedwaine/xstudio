#include "xstudio/session/session_object_actor.hpp"
#include "xstudio/json_store/json_store_actor.hpp"
#include "xstudio/utility/json_store.hpp"

using namespace xstudio::session;
using namespace xstudio;

SessionObjectActor::SessionObjectActor(
    caf::actor_config &cfg,
    const std::string &name,
    const utility::JsonStore &jsn)
    : utility::XStudioActor(cfg, name) 
{
    if (!jsn.is_null() && jsn.count("store") && !jsn["store"].is_null()) {

        json_store_ = spawn<json_store::JsonStoreActor>(
            utility::Uuid::generate(),
            static_cast<utility::JsonStore>(jsn["store"]),
            std::chrono::milliseconds(50));
    } else {

        json_store_ = spawn<json_store::JsonStoreActor>(
            utility::Uuid::generate(),
            utility::JsonStore(R"({})"_json),
            std::chrono::milliseconds(50));
    }

    link_to(json_store_);

}

void SessionObjectActor::on_exit() {
    // Perform any cleanup here
}

caf::message_handler SessionObjectActor::message_handler() {
    return {

        [=](json_store::get_json_atom atom) { return mail(atom).delegate(json_store_); },

        [=](json_store::get_json_atom atom, const std::string &path) {
            return mail(atom, path).delegate(json_store_);
        },

        [=](json_store::set_json_atom atom, const utility::JsonStore &json, const std::string &path) {
            return mail(atom, json, path).delegate(json_store_);
        },

    };
}

utility::JsonStore SessionObjectActor::serialise() {

    utility::JsonStore result;
    caf::scoped_actor sys(system());
    try {
        result["store"] = utility::request_receive<utility::JsonStore>(*sys, json_store_, json_store::get_json_atom_v);
    } catch (const std::exception &e) {
        spdlog::error("Exception in serialise: {}", e.what());
    }

    return result;
}