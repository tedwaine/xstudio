// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <caf/all.hpp>
#include "xstudio/atoms.hpp"
#include "xstudio/utility/uuid.hpp"
#include "xstudio/utility/container.hpp"
#include "xstudio/core/data_tree.hpp"

namespace xstudio {

namespace utility {
    class Container;
}

namespace core {


/* This base actor class provides a heirarchical structure for actors within
the xSTUDIO session data model. In particular it provides a framework for 
exposing dynamic properties in the UI (Qt/QML) layer.

An XStudioActor can have any number of children, which are also ObjectActors.
The children are managed in an ordered list. When a child is added, removed 
or relocated in the list the change is propagated up the tree accordingly.

An XStudioActor can have any number of properties. A property is simply a data
value held in a std::any container with an associated key for identification.
When a property is updated, the change is propagated up the tree of ObjectActors
allowing us to automatically update the UI and other dependent components.

*/

class XStudioActor : public caf::event_based_actor {
public:

    XStudioActor(caf::actor_config &cfg, const std::string &type, const std::string &name="", const utility::Uuid &uuid = utility::Uuid());

    virtual ~XStudioActor();

    caf::behavior make_behavior() override {
        return message_handler().or_else(extra_message_handlers().or_else(private_message_handler()));
    }

protected:

    friend class utility::Container;

    void on_exit() override;

    /** Override this to define the core message handler for your actor implementation. */
    virtual caf::message_handler message_handler() { return caf::message_handler{}; }

    /** Override this to implement on-demand property retrieval in your actor. This method
    is only called when the property is not found in the local property map. */
    virtual AnyPtr get_data_value(const int key) { return AnyPtr(); }

    /** Override this function to process a request to change a data value. Return 
    true if the change is allowed, false otherwise. Exceptions may be thrown to indicate errors. 
    For example, if you have a slider value that is clamped, you can reject a change that 
    falls outside a range with your own logic here.*/
    virtual bool ui_request_to_set_role_data(const int key, const AnyPtr &value) {
        return full_tree_state_.set_data_value_check(key, value);
    }

    /** Override this to define additional message handlers - for example message handlers from additional classes
    in the inheritance chain between your class and the XStudioActor root base class. */
    virtual caf::message_handler extra_message_handlers() {
        return caf::message_handler{};
    }

    /** Called whenever the list of children changes. Override this in derived classes to react to changes in the children list. */
    virtual void children_changed() {}

    /* Derived classes can override to route messages that aren't handled by their own or base class message
    handler. This is used by MediaContainerActor to forward 'add_media_atom' messages to the global 
    MediaLoaderActor, for example. */
    virtual caf::result<caf::message> final_delegate_message_handler(caf::message &msg) ;

    void set_ui_role_data(const int key, const AnyPtr &value) {
        if (full_tree_state_.set_data_value_check(key, value)) {
            mail(utility::event_atom_v, utility::property_atom_v, std::vector<int>(), key, full_tree_state_.get_data_value(key)).send(properties_events_group_);
        }
    }

    void set_ui_role_data(const int key, const char *value) {
        set_ui_role_data(key, std::string(value));
    }

    template <typename T>
    void set_ui_role_data(const int key, const T & value) {
        if (full_tree_state_.set_data_value_check(key, value)) {
            mail(utility::event_atom_v, utility::property_atom_v, std::vector<int>(), key, full_tree_state_.get_data_value(key)).send(properties_events_group_);
        }
    }

    template <typename T>
    std::optional<T> get_data_value(const int key) const {
        return full_tree_state_.get_data_value<T>(key);
    }

    void add_child(const caf::actor child, const utility::Uuid &before = utility::Uuid());
    void add_child(const utility::UuidActor &child, const utility::Uuid &before = utility::Uuid());
    void remove_child(const utility::UuidActor &child);

    void child_moved(const utility::Uuid &child_id, const utility::Uuid &before_child_id);

    int child_index(const utility::UuidActor &child) const;
    int child_index(const caf::strong_actor_ptr &child) const;

    utility::UuidActorVector children_;

    caf::event_based_actor *self() { return static_cast<caf::event_based_actor *>(this); }

    caf::actor as_actor() { return caf::actor_cast<caf::actor>(this); }

private:

    caf::message_handler private_message_handler();

    utility::AnyPtr __get_property(const int key) {
        utility::AnyPtr result = full_tree_state_.get_data_value(key);
        if (!result) {
            result = get_data_value(key); // Try to get it on-demand if not found locally
            if (result) {
                full_tree_state_.set_data_value(key, result);
            }
        }
        return result;
    }

    caf::actor properties_events_group_;
    ObjectDataTree full_tree_state_;

};

} // namespace utility
} // namespace xstudio