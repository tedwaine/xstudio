// SPDX-License-Identifier: Apache-2.0
#include "xstudio/atoms.hpp"
#include "xstudio/global/xstudio_actor_system.hpp"
#include "xstudio/json_store/json_store_actor.hpp"
#include "xstudio/ui/qml/model_data_ui.hpp"
#include "xstudio/ui/qml/module_data_ui.hpp"
#include "xstudio/plugin_manager/plugin_base.hpp"
#include "xstudio/ui/qml/helper_ui.hpp"
#include "xstudio/ui/qml/studio_ui.hpp"
#include <gtest/gtest.h>

#include <QApplication>
CAF_PUSH_WARNINGS
#include <QDebug>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QTimer>
CAF_POP_WARNINGS


using namespace xstudio;

class TestPlugin : public plugin::StandardPlugin {
public:
    TestPlugin(caf::actor_config &cfg) : plugin::StandardPlugin(cfg, "Test Plugin", utility::JsonStore()) {

        my_float_attr_ = add_float_attribute(
            "My Float Attribute", 
            "My Float Attribute",
            8.0f);
        my_float_attr_->expose_in_ui_attrs_group("Attrs Group");
        my_float_attr_->expose_in_ui_attrs_group("Attrs Group2");

        my_string_attr_ = add_string_attribute(
            "My String Attribute", 
            "My String Attribute",
            "Hello");
        my_string_attr_->expose_in_ui_attrs_group("Attrs Group");

        my_json_attr_ = add_json_attribute(
            "My JSON Attribute", 
            "My JSON Attribute",
            utility::JsonStore(nlohmann::json::parse(R"({"key": "value"})")));
        my_json_attr_->expose_in_ui_attrs_group("Attrs Group");

        test_toggle_attr_ = add_boolean_attribute(
            "Test Toggle Menu Item",
            "Test Toggle Menu Item",
            true);
        test_radio_attr_ = add_string_choice_attribute(
            "Test Radio Group Menu Item",
            "Test Radio Group Menu Item",
            "One",
            {"One", "Two", "Three"});
        test_radio_attr_->set_role_data(module::Attribute::Type, "RadioGroup");

        set_parent_actor_addr(caf::actor_cast<caf::actor_addr>(this));
        insert_menu_item(
            "MenusModelData QML test",
            "Backend Action",
            "Plugin",
            1.0f,
            nullptr,
            false,
            utility::Uuid(),
            "BACKEND_ACTION");
        insert_menu_item(
            "MenusModelData QML test",
            "Backend Toggle",
            "Plugin",
            2.0f,
            test_toggle_attr_);
        insert_menu_item(
            "MenusModelData QML test",
            "Backend Mode",
            "Plugin",
            3.0f,
            test_radio_attr_);
    }

    xstudio::module::FloatAttribute * my_float_attr_;
    xstudio::module::StringAttribute * my_string_attr_;
    xstudio::module::JsonAttribute * my_json_attr_;
    xstudio::module::BooleanAttribute *test_toggle_attr_;
    xstudio::module::StringChoiceAttribute *test_radio_attr_;

};

static const QByteArray qml_code = R"(
import QtQuick 2.15

import xstudio.qml.models 1.0
import xstudio.qml.helpers 1.0
import xStudio 1.0

Item {
    Component.onCompleted: {
        console.log("Component completed")
    }
    XsModuleData {
        id: moduleData
        groupName: "Attrs Group"
    }

    XsModuleData {
        id: moduleData2
        groupName: "Attrs Group2"
    }

    XsAttributeValue {
        id: float_val
        attributeTitle: "My Float Attribute"
        model: moduleData
        property bool trigger: false
        onTriggerChanged: {
            if (trigger) {
                value = 81.0
            }
        }
    }

    XsAttributeValue {
        id: string_val
        attributeTitle: "My String Attribute"
        model: moduleData
        property bool trigger: false
        onTriggerChanged: {
            if (trigger) {
                value = "Hello World"
            }
        }
    }

    XsAttributeValue {
        id: json_val
        attributeTitle: "My JSON Attribute"
        model: moduleData
        property bool trigger: false
        onTriggerChanged: {
            if (trigger) {
                value = {"key": 42}
            }
        }
    }

    XsAttributeValue {
        id: float_val2
        attributeTitle: "My Float Attribute"
        model: moduleData2
        property bool trigger: false
        onTriggerChanged: {
            if (trigger) {
                value = 4.0
            }
        }
    }


}
)";

static const QByteArray menu_qml_code = R"(
import QtQuick 2.15

import xstudio.qml.models 1.0
import xStudio 1.0

Item {
    XsMenusModel {
        id: test_menu_model
        modelDataName: "MenusModelData QML test"
    }

    XsMenuModelItem {
        id: test_menu_item
        menuModelName: test_menu_model.modelDataName
        menuPath: "Tools|Build"
        text: "Run Build"
        menuItemType: "toggle"
        menuItemPosition: 2
        isChecked: true
        choices: ["Debug", "Release"]
        currentChoice: "Debug"
        userData: "RUN_BUILD"
    }
}
)";

QObject * float_val_obj = nullptr;
QObject * float_val2_obj = nullptr;
QObject * string_val_obj = nullptr;
QObject * json_val_obj = nullptr;
QObject * test_menu_model_obj = nullptr;
QObject * test_menu_item_obj = nullptr;
caf::actor test_plugin;

void my_handler(int s) {
    // force error
    float * badPtr;
    badPtr = (float *)234549;
    delete badPtr;
}

class MyApp : public QGuiApplication {
public:
    MyApp(int &argc, char **argv) : QGuiApplication(argc, argv) {}
    bool notify(QObject *receiver, QEvent *event) override {
        //qDebug() << "Notifying receiver:" << receiver << "event:" << event;
        return QGuiApplication::notify(receiver, event);
    }
};

void process_ui_events();

int main(int argc, char *argv[]) { 

        struct sigaction sigIntHandler;
        sigIntHandler.sa_handler = my_handler;
        sigemptyset(&sigIntHandler.sa_mask);
        sigIntHandler.sa_flags = 0;
        sigaction(SIGINT, &sigIntHandler, nullptr);

    ::testing::InitGoogleTest(&argc, argv); 
    CafActorSystem::instance();

    using namespace xstudio;

    utility::start_logger();

    // this call sets up the CAF actor system

    // creates the 'global' actor that manages many of xstudio's core components
    auto global_actor = CafActorSystem::global_actor(false, false, "XStudio");

    {
        caf::scoped_actor self{CafActorSystem::system()};
        test_plugin = self->spawn<TestPlugin>();
        self->send(test_plugin, module::connect_to_ui_atom_v);
    }

    auto app = std::make_unique<MyApp>(argc, argv);

    // On macOS, calling QCoreApplication::processEvents() before
    // QCoreApplication::exec() has ever run triggers Qt's lazy
    // NSApplication bootstrap (ensureNSAppInitialized), which can hang
    // indefinitely. Running (and immediately quitting) a real event loop
    // once up front forces Qt through its normal startup path instead,
    // so the processEvents() calls further down and in the TEST bodies
    // below behave correctly.
    QTimer::singleShot(0, app.get(), &QCoreApplication::quit);
    app->exec();

    auto engine = std::make_unique<QQmlApplicationEngine>();
    //caf::actor viewport_actor = self->spawn<GLXWindowViewportActor>();

    ui::qml::setup_xstudio_qml_emgine(
        static_cast<QQmlEngine *>(engine.get()), CafActorSystem::system());

    engine->loadData(qml_code);

    for (auto obj : engine->rootObjects()) {
        // dump_children(obj);
        auto js = obj->children();
        for (auto &js_obj : js) {
            if (!(js_obj->metaObject() && std::string(js_obj->metaObject()->className()).find("XsAttributeValue") == 0)) continue;
            QQmlContext* const context = qmlContext(js_obj);
            if (context && context->nameForObject(js_obj) == "float_val") {
                float_val_obj = js_obj;                
            }
            if (context && context->nameForObject(js_obj) == "float_val2") {
                float_val2_obj = js_obj;                
            }
            if (context && context->nameForObject(js_obj) == "string_val") {
                string_val_obj = js_obj;                
            }
            if (context && context->nameForObject(js_obj) == "json_val") {
                json_val_obj = js_obj;                
            }
        }
    }

    auto menu_engine = std::make_unique<QQmlApplicationEngine>();
    ui::qml::setup_xstudio_qml_emgine(
        static_cast<QQmlEngine *>(menu_engine.get()), CafActorSystem::system());
    menu_engine->loadData(menu_qml_code);
    for (auto obj : menu_engine->rootObjects()) {
        for (auto child : obj->children()) {
            QQmlContext *const context = qmlContext(child);
            if (context && context->nameForObject(child) == "test_menu_model") {
                test_menu_model_obj = child;
            }
            if (context && context->nameForObject(child) == "test_menu_item") {
                test_menu_item_obj = child;
            }
        }
    }

    auto result = RUN_ALL_TESTS();

    menu_engine.reset();
    engine.reset();
    process_ui_events();
    anon_send_exit(test_plugin, caf::exit_reason::user_shutdown);
    process_ui_events();
    test_plugin = caf::actor();
    app.reset();

    anon_send_exit(global_actor, caf::exit_reason::user_shutdown);
    usleep(500000);
    global_actor = caf::actor();
    CafActorSystem::exit();
    utility::stop_logger();

    return result;
}


void process_ui_events() {
    usleep(100000); // sleep for 100ms to allow the UI to update
    QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
}

TEST(UIModelDataTest, QmlItemsExist) { 
    
    ASSERT_NE(float_val_obj, nullptr);
    ASSERT_NE(float_val2_obj, nullptr);
    ASSERT_NE(string_val_obj, nullptr);
    ASSERT_NE(json_val_obj, nullptr);
    ASSERT_NE(test_menu_model_obj, nullptr);
    ASSERT_NE(test_menu_item_obj, nullptr);

}

TEST(MenusModelDataTest, ExposesMenuRoles) {
    ui::qml::MenusModelData model;

    const QStringList expected_roles = {
        "uuid",
        "menu_model",
        "menu_item_type",
        "name",
        "is_checked",
        "choices",
        "choices_ids",
        "current_choice",
        "combo_box_options_enabled",
        "hotkey_uuid",
        "menu_icon",
        "custom_menu_qml",
        "menu_tooltip",
        "user_data",
        "hotkey_sequence",
        "menu_item_enabled",
        "menu_item_context",
        "watch_visibility"};

    EXPECT_EQ(model.roles(), expected_roles);
    for (const auto &role : expected_roles) {
        const int role_id = model.roleId(role);
        EXPECT_GE(role_id, ui::qml::JSONTreeModel::Roles::LASTROLE) << role.toStdString();
        EXPECT_EQ(model.roleName(role_id), role);
    }
    EXPECT_EQ(model.roleId("not_a_menu_role"), -1);
}

TEST(MenusModelDataTest, ExposesMenuHierarchy) {
    ui::qml::MenusModelData model;
    model.setModelData(nlohmann::json::parse(R"([
        {
            "menu_item_type": "menu",
            "name": "File",
            "menu_item_enabled": true,
            "children": [
                {
                    "menu_item_type": "button",
                    "name": "Open",
                    "menu_item_enabled": true,
                    "hotkey_sequence": "Ctrl+O"
                }
            ]
        }
    ])"));

    ASSERT_EQ(model.rowCount(), 1);
    const QModelIndex file_menu = model.index(0, 0);
    ASSERT_TRUE(file_menu.isValid());
    EXPECT_EQ(model.get(file_menu, "menu_item_type").toString(), "menu");
    EXPECT_EQ(model.get(file_menu, "name").toString(), "File");
    EXPECT_TRUE(model.get(file_menu, "menu_item_enabled").toBool());

    ASSERT_EQ(model.rowCount(file_menu), 1);
    const QModelIndex open_item = model.index(0, 0, file_menu);
    ASSERT_TRUE(open_item.isValid());
    EXPECT_EQ(model.get(open_item, "menu_item_type").toString(), "button");
    EXPECT_EQ(model.get(open_item, "name").toString(), "Open");
    EXPECT_EQ(model.get(open_item, "hotkey_sequence").toString(), "Ctrl+O");
}

TEST(MenusModelDataTest, UpdatesMenuRoleData) {
    ui::qml::MenusModelData model;
    model.setModelData(nlohmann::json::parse(R"([
        {
            "menu_item_type": "checkbox",
            "name": "Grid",
            "is_checked": false,
            "current_choice": "Off"
        }
    ])"));

    const QModelIndex menu_item = model.index(0, 0);
    ASSERT_TRUE(menu_item.isValid());
    EXPECT_TRUE(model.set(menu_item, true, "is_checked"));
    EXPECT_TRUE(model.get(menu_item, "is_checked").toBool());
    EXPECT_TRUE(model.set(menu_item, "On", "current_choice"));
    EXPECT_EQ(model.get(menu_item, "current_choice").toString(), "On");
}

TEST(MenusModelDataTest, ReceivesItemsInsertedFromQml) {
    auto *model = qobject_cast<ui::qml::MenusModelData *>(test_menu_model_obj);
    ASSERT_NE(model, nullptr);

    process_ui_events();
    process_ui_events();

    const QModelIndex tools_menu = model->search(QString("Tools"), "name");
    ASSERT_TRUE(tools_menu.isValid());
    EXPECT_EQ(model->get(tools_menu, "menu_item_type").toString(), "menu");

    const QModelIndex build_menu = model->search(QString("Build"), "name", tools_menu);
    ASSERT_TRUE(build_menu.isValid());
    EXPECT_EQ(model->get(build_menu, "menu_item_type").toString(), "menu");

    const QModelIndex build_item = model->search(QString("Run Build"), "name", build_menu);
    ASSERT_TRUE(build_item.isValid());
    EXPECT_EQ(model->get(build_item, "menu_item_type").toString(), "toggle");
    EXPECT_TRUE(model->get(build_item, "is_checked").toBool());
    EXPECT_EQ(model->get(build_item, "current_choice").toString(), "Debug");
    EXPECT_EQ(model->get(build_item, "user_data").toString(), "RUN_BUILD");
    EXPECT_EQ(
        model->get(build_item, "choices").toStringList(),
        QStringList({"Debug", "Release"}));
}

TEST(MenusModelDataTest, ReceivesRoleUpdatesFromQmlMenuItem) {
    auto *model = qobject_cast<ui::qml::MenusModelData *>(test_menu_model_obj);
    ASSERT_NE(model, nullptr);
    ASSERT_NE(test_menu_item_obj, nullptr);

    ASSERT_TRUE(test_menu_item_obj->setProperty("isChecked", false));
    ASSERT_TRUE(test_menu_item_obj->setProperty("currentChoice", "Release"));
    process_ui_events();
    process_ui_events();

    const QModelIndex tools_menu = model->search(QString("Tools"), "name");
    ASSERT_TRUE(tools_menu.isValid());
    const QModelIndex build_menu = model->search(QString("Build"), "name", tools_menu);
    ASSERT_TRUE(build_menu.isValid());
    const QModelIndex build_item = model->search(QString("Run Build"), "name", build_menu);
    ASSERT_TRUE(build_item.isValid());

    EXPECT_FALSE(model->get(build_item, "is_checked").toBool());
    EXPECT_EQ(model->get(build_item, "current_choice").toString(), "Release");
}

TEST(MenusModelDataTest, ReceivesItemsAddedByPlugin) {
    auto *model = qobject_cast<ui::qml::MenusModelData *>(test_menu_model_obj);
    ASSERT_NE(model, nullptr);

    process_ui_events();
    process_ui_events();

    const QModelIndex plugin_menu = model->search(QString("Plugin"), "name");
    ASSERT_TRUE(plugin_menu.isValid());
    const QModelIndex backend_action =
        model->search(QString("Backend Action"), "name", plugin_menu);
    ASSERT_TRUE(backend_action.isValid());
    EXPECT_EQ(model->get(backend_action, "menu_item_type").toString(), "button");
    EXPECT_EQ(model->get(backend_action, "user_data").toString(), "BACKEND_ACTION");
}

TEST(MenusModelDataTest, ReceivesToggleItemAddedByPlugin) {
    auto *model = qobject_cast<ui::qml::MenusModelData *>(test_menu_model_obj);
    ASSERT_NE(model, nullptr);

    process_ui_events();
    process_ui_events();

    const QModelIndex plugin_menu = model->search(QString("Plugin"), "name");
    ASSERT_TRUE(plugin_menu.isValid());
    const QModelIndex toggle_item =
        model->search(QString("Backend Toggle"), "name", plugin_menu);
    ASSERT_TRUE(toggle_item.isValid());
    EXPECT_EQ(model->get(toggle_item, "menu_item_type").toString(), "toggle");
    EXPECT_TRUE(model->get(toggle_item, "is_checked").toBool());
    EXPECT_TRUE(model->get(toggle_item, "menu_item_enabled").toBool());
}

TEST(MenusModelDataTest, ReceivesRadioGroupItemAddedByPlugin) {
    auto *model = qobject_cast<ui::qml::MenusModelData *>(test_menu_model_obj);
    ASSERT_NE(model, nullptr);

    process_ui_events();
    process_ui_events();

    const QModelIndex plugin_menu = model->search(QString("Plugin"), "name");
    ASSERT_TRUE(plugin_menu.isValid());
    const QModelIndex radio_item =
        model->search(QString("Backend Mode"), "name", plugin_menu);
    ASSERT_TRUE(radio_item.isValid());
    EXPECT_EQ(model->get(radio_item, "menu_item_type").toString(), "radiogroup");
    EXPECT_EQ(model->get(radio_item, "current_choice").toString(), "One");
    EXPECT_EQ(
        model->get(radio_item, "choices").toStringList(),
        QStringList({"One", "Two", "Three"}));
}


TEST(UIModelDataTest, FloatValRead) { 

    process_ui_events();
    process_ui_events();
    ASSERT_EQ(float_val_obj->property("value").toFloat(), 8.0f);
    ASSERT_EQ(float_val2_obj->property("value").toFloat(), 8.0f);

}

TEST(UIModelDataTest, ChangeFloatValFromBackend) { 
    
    caf::scoped_actor self{CafActorSystem::system()};

    utility::request_receive<bool>(
        *self,
        test_plugin,
        module::change_attribute_value_atom_v,
        "My Float Attribute",
        int(module::Attribute::Value),
        true,
        utility::JsonStore(nlohmann::json(-8.0f)));

    process_ui_events();

    ASSERT_EQ(float_val_obj->property("value").toFloat(), -8.0f);
    ASSERT_EQ(float_val2_obj->property("value").toFloat(), -8.0f);
        
}

TEST(UIModelDataTest, ChangeFloatValFromFrontend) { 
    
    caf::scoped_actor self{CafActorSystem::system()};

    float_val_obj->setProperty("trigger", true);
    process_ui_events();

    auto val = utility::request_receive<utility::JsonStore>(
        *self,
        test_plugin,
        module::attribute_value_atom_v,
        "My Float Attribute");

    std::cerr << "val " << val.dump() << std::endl;
    ASSERT_TRUE(val.is_number_float());
    ASSERT_EQ(val.get<float>(), 81.0f);

    float_val2_obj->setProperty("trigger", true);
    process_ui_events();

    val = utility::request_receive<utility::JsonStore>(
        *self,
        test_plugin,
        module::attribute_value_atom_v,
        "My Float Attribute");

    ASSERT_TRUE(val.is_number_float());
    ASSERT_EQ(val.get<float>(), 4.0f);
    ASSERT_EQ(float_val2_obj->property("value").toFloat(), 4.0f);

}

TEST(UIModelDataTest, StringValRead) { 
    
    ASSERT_NE(string_val_obj, nullptr);
    ASSERT_EQ(string_val_obj->property("value").toString(), "Hello");

}

TEST(UIModelDataTest, ChangeStringValFromBackend) { 
    
    caf::scoped_actor self{CafActorSystem::system()};

    utility::request_receive<bool>(
        *self,
        test_plugin,
        module::change_attribute_value_atom_v,
        "My String Attribute",
        int(module::Attribute::Value),
        true,
        utility::JsonStore(nlohmann::json("World")));

    process_ui_events();

    ASSERT_EQ(string_val_obj->property("value").toString(), "World");
        
}

TEST(UIModelDataTest, ChangeStringValFromFrontend) { 
    
    caf::scoped_actor self{CafActorSystem::system()};

    string_val_obj->setProperty("trigger", true);
    process_ui_events();

    auto val = utility::request_receive<utility::JsonStore>(
        *self,
        test_plugin,
        module::attribute_value_atom_v,
        "My String Attribute");

    ASSERT_TRUE(val.is_string());
    ASSERT_EQ(val.get<std::string>(), "Hello World");

}

TEST(UIModelDataTest, JsonValRead) { 
    
    ASSERT_NE(json_val_obj, nullptr);
    ASSERT_EQ(ui::qml::qvariant_to_json(json_val_obj->property("value")), nlohmann::json::parse(R"({"key":"value"})"));

}

TEST(UIModelDataTest, ChangeJsonValFromBackend) { 
    
    caf::scoped_actor self{CafActorSystem::system()};

    utility::request_receive<bool>(
        *self,
        test_plugin,
        module::change_attribute_value_atom_v,
        "My JSON Attribute",
        int(module::Attribute::Value),
        true,
        utility::JsonStore(nlohmann::json::parse(R"({"something":"else"})")));

    process_ui_events();

    ASSERT_EQ(ui::qml::qvariant_to_json(json_val_obj->property("value")), nlohmann::json::parse(R"({"something":"else"})"));
        
}

TEST(UIModelDataTest, ChangeJsonValFromFrontend) { 
    
    caf::scoped_actor self{CafActorSystem::system()};

    json_val_obj->setProperty("trigger", true);
    process_ui_events();

    auto val = utility::request_receive<utility::JsonStore>(
        *self,
        test_plugin,
        module::attribute_value_atom_v,
        "My JSON Attribute");

    ASSERT_TRUE(val.is_object());
    ASSERT_EQ(val.get<nlohmann::json>(), nlohmann::json::parse(R"({"key":42})"));

}
