// SPDX-License-Identifier: Apache-2.0
#include "xstudio/ui/qml/new_session_model_ui.hpp"

using namespace xstudio::ui::qml;

// SPDX-License-Identifier: Apache-2.0
#include <caf/actor_registry.hpp>
#include <cctype>
#include <optional>

#include "xstudio/ui/qml/helper_ui.hpp"
#include "xstudio/thumbnail/thumbnail.hpp"
#include "xstudio/module/attribute.hpp"
#include "xstudio/utility/notification_handler.hpp"
#include "xstudio/session/session_actor.hpp"
#include "xstudio/bookmark/enums.hpp"
#include "xstudio/core/xstudio_actor.hpp"

CAF_PUSH_WARNINGS
#include <QQmlExtensionPlugin>
CAF_POP_WARNINGS

using namespace xstudio;
using namespace xstudio::ui::qml;
using namespace xstudio::utility;
using namespace xstudio::core;

#define SETUP_ROLES(enumName)\
{\
    QStringList enumStrings(QString(enumName##Strings.data()).split(QRegularExpression("\\W+"), Qt::SkipEmptyParts));\
    assert((enumName##All.size()-1) == enumStrings.size());\
    int i = 0;\
    auto pp = enumName##All.begin();\
    pp++;\
    while (pp != enumName##All.end()) {\
        data_roles_[*pp] = enumStrings[i].toUtf8();\
        data_roles_inverse_[enumStrings[i++]] = (*(pp++));\
    }\
}

namespace {

    // Strictly matches the canonical 8-4-4-4-12 hex form, e.g.
    // '5f56abd3-7557-42b9-b19a-881609257dc1'
    bool is_canonical_uuid_string(const std::string &s) {
        if (s.size() != 36)
            return false;
        for (size_t i = 0; i < s.size(); ++i) {
            if (i == 8 || i == 13 || i == 18 || i == 23) {
                if (s[i] != '-')
                    return false;
            } else if (!std::isxdigit(static_cast<unsigned char>(s[i]))) {
                return false;
            }
        }
        return true;
    }

    std::optional<UuidVector> uuid_vector_from_json(const nlohmann::json &j) {
        if (!j.is_array() || j.empty())
            return std::nullopt;
        UuidVector result;
        result.reserve(j.size());
        for (const auto &el : j) {
            if (!el.is_string())
                return std::nullopt;
            const auto &s = el.get_ref<const std::string &>();
            if (!is_canonical_uuid_string(s))
                return std::nullopt;
            result.emplace_back(s);
        }
        return result;
    }

    AnyPtr anyPtrFromQVariant(const QVariant &var) {

        if (var.isNull() || !var.isValid())
            return nullptr;

        switch (QMetaType::Type(var.typeId())) {
        case QMetaType::Bool:
            return std::make_shared<const std::any>(var.toBool());
            break;
        case QMetaType::Double:
            return std::make_shared<const std::any>((double)var.toReal());
            break;
        case QMetaType::Float:
            return std::make_shared<const std::any>(var.toFloat());
            break;
        case QMetaType::Long:
        case QMetaType::LongLong:
        case QMetaType::Short:
        case QMetaType::ULong:
        case QMetaType::ULongLong:
        case QMetaType::UShort:
        case QMetaType::UInt:
        case QMetaType::SChar:
        case QMetaType::UChar:
        case QMetaType::Int:
            return std::make_shared<const std::any>(var.toInt());
            break;
        case QMetaType::QString:
            return std::make_shared<const std::any>(var.toString().toStdString());
            break;
        case QMetaType::QUuid:
            return std::make_shared<const std::any>(UuidFromQUuid(var.toUuid()));
            break;
        case QMetaType::QUrl:
            return std::make_shared<const std::any>(UriFromQUrl(var.toUrl()));
            break;
        case QMetaType::QVector4D: {
            auto p = var.value<QVector4D>();
            return std::make_shared<const std::any>(Imath::V4f(p.x(), p.y(), p.z(), p.w()));
        } break;
        case QMetaType::QColor: {
            auto c = var.value<QColor>();
            return std::make_shared<const std::any>(ColourTriplet(
                c.redF(),
                c.greenF(),
                c.blueF(),
                c.alphaF()
            ));
        } break;
        }


        const nlohmann::json json_value = qvariant_to_json(var);
        if (json_value.is_boolean()) {
            return std::make_shared<const std::any>(json_value.get<bool>());
        } else if (json_value.is_number_integer()) {
            return std::make_shared<const std::any>(json_value.get<int>());
        } else if (json_value.is_number_float()) {
            return std::make_shared<const std::any>(json_value.get<float>());
        } else if (json_value.is_string()) {
            return std::make_shared<const std::any>(json_value.get<std::string>());
        } else if (auto uuids = uuid_vector_from_json(json_value)) {
            return std::make_shared<const std::any>(std::move(*uuids));
        }

         if(var.canConvert<QColor>()) {
            const QColor c = var.value<QColor>();
            return std::make_shared<const std::any>(ColourTriplet(
                c.redF(),
                c.greenF(),
                c.blueF(),
                c.alphaF()
            )); }

        return std::make_shared<const std::any>(json_value);
    }

    QVariant qvariantFromAnyPtr(const AnyPtr &var) {
        if (!var) {
            return QVariant();
        }
        const std::any &a = *var;
        if (a.type() == typeid(caf::actor_addr))
            return actorToQString(CafSystemObject::get_actor_system(), std::any_cast<const caf::actor_addr &>(a));
        if (a.type() == typeid(caf::actor))
            return actorToQString(CafSystemObject::get_actor_system(), std::any_cast<const caf::actor &>(a));
        if (a.type() == typeid(std::string))
            return QString::fromStdString(std::any_cast<const std::string &>(a));
        if (a.type() == typeid(caf::uri))
            return QUrlFromUri(std::any_cast<const caf::uri &>(a));
        if (a.type() == typeid(int64_t))
            return std::any_cast<int64_t>(a);
        if (a.type() == typeid(int))
            return std::any_cast<int>(a);
        if (a.type() == typeid(bool))
            return std::any_cast<bool>(a);
        if (a.type() == typeid(float))
            return std::any_cast<float>(a);
        if (a.type() == typeid(double))
            return std::any_cast<double>(a);
        if (a.type() == typeid(Uuid))
            return QUuidFromUuid(std::any_cast<Uuid>(a));
        if (a.type() == typeid(ColourTriplet))
            return QColor(std::max(0, std::min(255, int(round(std::any_cast<const ColourTriplet &>(a).r * 255.0f)))),
                          std::max(0, std::min(255, int(round(std::any_cast<const ColourTriplet &>(a).g * 255.0f)))),
                          std::max(0, std::min(255, int(round(std::any_cast<const ColourTriplet &>(a).b * 255.0f)))),
                          std::max(0, std::min(255, int(round(std::any_cast<const ColourTriplet &>(a).a * 255.0f)))));
        if (a.type() == typeid(JsonStore))
            return json_to_qvariant(std::any_cast<const JsonStore &>(a));        
        if (a.type() == typeid(nlohmann::json))
            return json_to_qvariant(std::any_cast<const nlohmann::json &>(a));
        if (a.type() == typeid(thumbnail::ThumbnailBufferPtr)) {
            const auto &buf = std::any_cast<const thumbnail::ThumbnailBufferPtr &>(a);
            std::cerr << "Creating QImage from thumbnail buffer..." << std::endl;
            return QImage(
                    (uchar *)&(buf->data()[0]),
                    buf->width(),
                    buf->height(),
                    3 * buf->width(),
                    QImage::Format_RGB888);
        }
        if (a.type() == typeid(utility::UuidList)) {
            const auto &vec = std::any_cast<const utility::UuidList &>(a);
            QVariantList img(vec.size());
            int i = 0;
            for (const auto uuid: vec) {
                img[i] = QUuidFromUuid(uuid);
                ++i;
            }
            return img;
        }  
        if (a.type() == typeid(std::vector<float>)) {
            const auto &vec = std::any_cast<const std::vector<float> &>(a);
            QVariantList img(vec.size());
            for (size_t i = 0; i < vec.size(); ++i) {
                img[i] = vec[i];
            }
            return img;
        }        
        if (a.type() == typeid(std::vector<int>)) {
            const auto &vec = std::any_cast<const std::vector<int> &>(a);
            QVariantList img(vec.size());
            for (size_t i = 0; i < vec.size(); ++i) {
                img[i] = vec[i];
            }
            return img;
        }
        if (a.type() == typeid(std::vector<std::string>)) {
            const auto &vec = std::any_cast<const std::vector<std::string> &>(a);
            QVariantList img(vec.size());
            for (size_t i = 0; i < vec.size(); ++i) {
                img[i] = QString::fromStdString(vec[i]);
            }
            return img;
        }
        if (a.type() == typeid(utility::UuidVector)) {
            const auto &vec = std::any_cast<const utility::UuidVector &>(a);
            QVariantList img(vec.size());
            for (size_t i = 0; i < vec.size(); ++i) {
                img[i] = QUuidFromUuid(vec[i]);
            }
            return img;
        }
        if (a.type() == typeid(Imath::V3f)) {
            const auto &vec = std::any_cast<const Imath::V3f &>(a);
            QVariantList img(3);
            img[0] = vec.x;
            img[1] = vec.y;
            img[2] = vec.z;
            return img;
        }
        if (a.type() == typeid(Imath::V4f)) {
            const auto &vec = std::any_cast<const Imath::V4f &>(a);
            QVector4D pt(vec.x, vec.y, vec.z, vec.w);
            return pt;
        }
        if (a.type() == typeid(fs::file_time_type)) {
            const auto &time = std::any_cast<const fs::file_time_type &>(a);
            QDateTime qt_time = QDateTime::fromMSecsSinceEpoch(std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count());
            return qt_time;
        }
        std::cerr << "Bailing out, unknown type: " << a.type().name() << std::endl;

        return QVariant();
    }
}

UIDataModel::UIDataModel(QObject *parent) : super(parent) {
}

void UIDataModel::init(caf::actor_system &_system) {

    super::init(_system);

    values_ = new XsQmlPropertyMap(this);
    QObject::connect(values_, &XsQmlPropertyMap::updateValueRequest, this, &UIDataModel::handleUpdateValueRequest);

    // We can defined custom message handlers here so that messages can be
    // received from other components (actors) in xSTUDIO. In this case we will
    // be interfacing with the plugin backend
    set_message_handler([=](caf::actor_companion * /*self*/) -> caf::message_handler {
        return message_handler().or_else(core_message_handler());
    });

    for (const auto &p : data_roles_inverse_.keys()) {
        values_->insert(p, QVariant());
    }
    emit valuesChanged();

}

std::string get_name(const ObjectDataTreePtr &node) {
    if (node) {
        auto n = node->get_data_value<std::string>(session::nameRole);
        return n ? *n : "";
    }
    return "";
}

caf::message_handler UIDataModel::core_message_handler() {
    return caf::message_handler {
        [=](broadcast::broadcast_down_atom, const caf::actor_addr & /*downed_actor*/) {
        },
        [=](event_atom, move_children_atom, const std::vector<int> &index_in_tree, const int row, int destination_row) {
        
            QModelIndex parent_index = QModelIndex();
            for (const auto &i: index_in_tree) {
                parent_index = index(i, 0, parent_index);
            }
            ObjectDataTree * node = const_cast<ObjectDataTree *>(UIDataModel::node_from_index(parent_index));
            if (node && node->num_nodes() > row && node->num_nodes() >= destination_row) {

                if (destination_row > row) {
                    if (!beginMoveRows(parent_index, row, row, parent_index, destination_row)) {
                        spdlog::warn("Failed to begin move rows");
                        return;
                    }
                } else {
                    if (!beginMoveRows(parent_index, row, row, parent_index, destination_row)) {
                        spdlog::warn("Failed to begin move rows");
                        return;
                    }
                }

                node->move_node(row, destination_row);
                endMoveRows();

            }

        },
        [=](event_atom, remove_children_atom, std::vector<int> index_in_tree) {

            if (index_in_tree.empty())
                return;
            QModelIndex parent_index = QModelIndex();
            int row = index_in_tree.back();
            index_in_tree.pop_back();
            for (const auto &i: index_in_tree) {
                parent_index = index(i, 0, parent_index);
            }
            ObjectDataTree * node = const_cast<ObjectDataTree *>(UIDataModel::node_from_index(parent_index));
            if (node && node->num_nodes() > row) {
                beginRemoveRows(parent_index, row, row);
                unregister_subtree(node->get_node(row).get());
                node->remove_node(row);
                endRemoveRows();
            }

        },

        [=](event_atom, add_children_atom, std::vector<int> index_in_tree, const int insertion_index) {

            QModelIndex parent_index = QModelIndex();
            for (const auto &i: index_in_tree) {
                parent_index = index(i, 0, parent_index);
            }
            ObjectDataTree * node = const_cast<ObjectDataTree *>(UIDataModel::node_from_index(parent_index));
            if (node) {
                beginInsertRows(parent_index, insertion_index, insertion_index);
                endInsertRows();
                emit lengthChanged();
            }

        },

        [=](event_atom, property_atom, const std::vector<int> &index_in_tree, const int key, const AnyPtr &value) {

            QModelIndex parent_index = QModelIndex();
            for (const auto &i: index_in_tree) {
                parent_index = index(i, 0, parent_index);
            }
            ObjectDataTree * node = const_cast<ObjectDataTree *>(UIDataModel::node_from_index(parent_index));
            if (node && data_roles_.contains(key)) {
                try {
                    if (node->set_data_value_check(key, value)) {                        
                        emit dataChanged(parent_index, parent_index, {key});
                        if (node == root_.get()) {
                            auto p = data_roles_.find(key);
                            if (p != data_roles_.end()) {
                                values_->setPropertyFromBackend(p.value(), qvariantFromAnyPtr(value));
                                QVariant variant = qvariantFromAnyPtr(value);
                                QVariant dat = values_->value(p.value());
                            }
                        }
                    }
                } catch (const std::exception &e) {
                    std::cerr << "Exception in set_data_value_check: " << e.what() << std::endl;
                }
            }
        },
        [=](const ObjectDataTreePtr &child_data) {

            if (self()->current_sender() != source_of_data_)
                return;

            set_root(child_data);
            for (const auto &p : data_roles_inverse_.keys()) {
                values_->setPropertyFromBackend(p.toStdString().c_str(), qvariantFromAnyPtr(child_data->get_data_value(data_roles_inverse_[p])));
            }

        },
        [=](event_atom, add_children_atom, std::vector<int> index_in_tree, const int insertion_index, const ObjectDataTreePtr &__child_data, const utility::Uuid &child_id, const std::string & name) {

            std::string nm;
            auto nn = __child_data->get_data_value<std::string>(session::nameRole);
            if (nn) {
                nm = *nn;
            }

            if (child_id != *(root_->get_data_value<utility::Uuid>(session::uuidRole))) {
                // return;
            }

            QModelIndex parent_index = QModelIndex();
            for (const auto &ii : index_in_tree) {
                parent_index = index(ii, 0, parent_index);
                if (!parent_index.isValid()) break;
            }

            // New row lands at index num_rows (the old row count), so begin/endInsertRows
            // must announce that same row, not num_rows+1 (which is out of bounds and
            // leaves views unable to resolve the new index).
            ObjectDataTree * node = const_cast<ObjectDataTree *>(UIDataModel::node_from_index(parent_index));
            std::cerr << "Inserting child at index: " << insertion_index << " row count: " << rowCount(parent_index) << std::endl;
            beginInsertRows(parent_index, insertion_index, insertion_index);
            if (node) {
                auto cd = __child_data->deep_copy(node);
                register_subtree(cd.get());
                node->insert_node(cd, insertion_index);
            }
            endInsertRows();

            std::string nm2;
            nn = __child_data->get_data_value<std::string>(session::nameRole);
            if (nn) {
                nm2 = *nn;
            }

            std::cerr << "Inserting child at index: " << insertion_index << " row count: " << rowCount(parent_index) <<  " into " << nm
            << " at node " << nm2 << std::endl;

            emit lengthChanged();
            

        },
        [=](model_data::watch_model_data_atom, caf::actor data_source) {
            set_source_of_data(data_source);
        },
        [=](property_atom, const AnyPtr &value, const int key, const uint64_t ui_layer_node_id) {

            // this is a response to a request for missing data

        },
        [=](bool value) {
        },
        [=](utility::event_atom, utility::change_atom) {
        }/*,
        [=](caf::message &m) {
            spdlog::warn(
                "{} : unrecognised message received. Message content: {}",
                __PRETTY_FUNCTION__,
                to_string(m));
        }*/};
}

void UIDataModel::handleUpdateValueRequest(const QString &key, const QVariant &value) {

    if (!source_of_data_)
        return;
    auto p = data_roles_inverse_.find(key);
    if (p == data_roles_inverse_.end())
        return;
    qDebug() << "Updating value for key:" << key << "with value:" << value;
    self()->mail(property_atom_v, p.value(), anyPtrFromQVariant(value)).send(source_of_data_);

}

void UIDataModel::set_source_of_data(caf::actor source) {

    // No change?
    if (source_of_data_ == source)
        return;

    // Leave the previous source of data's broadcast group if we have one.
    if (source_of_data_)
        self()->mail(property_atom_v, broadcast::leave_broadcast_atom_v, as_actor()).send(source_of_data_);

    source_of_data_ = std::move(source);
    if (source_of_data_) {

        scoped_actor sys(self()->home_system());
        // JKoin the new source of data's broadcast group.

        // Request the full model data of the new source
        auto child_data = request_receive<ObjectDataTreePtr>(*sys, source_of_data_, property_atom_v, as_actor());

        set_root(child_data);
        for (const auto &p : data_roles_inverse_.keys()) {
            values_->setPropertyFromBackend(p.toStdString().c_str(), qvariantFromAnyPtr(child_data->get_data_value(data_roles_inverse_[p])));
        }

    } else {
        set_root(ObjectDataTreePtr(new ObjectDataTree()));
    }

}

void UIDataModel::set_root(const ObjectDataTreePtr &root) {

    beginResetModel();
    nodes_by_id_.clear();
    ids_by_node_.clear();
    root_ = root;
    if (root_)
        register_subtree(root_.get());
    endResetModel();
    emit lengthChanged();
}

void UIDataModel::register_subtree(const ObjectDataTree *node) {
    if (!node) { 
        spdlog::warn("Attempted to register a null subtree");
        return;
    }
    const quintptr id = next_id_++;
    nodes_by_id_[id]  = node;
    ids_by_node_[node] = id;
    for (const auto &child : (*node))
        register_subtree(child.get());
}

void UIDataModel::unregister_subtree(const ObjectDataTree *node) {
    for (const auto &child : (*node))
        unregister_subtree(child.get());
    auto it = ids_by_node_.find(node);
    if (it != ids_by_node_.end()) {
        nodes_by_id_.erase(it->second);
        ids_by_node_.erase(it);
    }
}

const ObjectDataTree *UIDataModel::node_from_index(const QModelIndex &index) const {
    if (!index.isValid())
        return root_.get();
    auto it = nodes_by_id_.find(index.internalId());
    return it != nodes_by_id_.end() ? it->second : nullptr;
}

quintptr UIDataModel::id_of(const ObjectDataTree *node) const {
    auto it = ids_by_node_.find(node);
    return it != ids_by_node_.end() ? it->second : 0;
}

int UIDataModel::rowCount(const QModelIndex &parent) const {

    const ObjectDataTree *node = node_from_index(parent);
    const int rt = node ? static_cast<int>(node->num_nodes()) : 0;
    // qDebug() << "Row count for parent" << parent << "is" << rt;
    return rt;
}

int UIDataModel::columnCount(const QModelIndex &parent) const { return 1; }

bool UIDataModel::hasChildren(const QModelIndex &parent) const { return rowCount(parent) != 0; }


QModelIndex UIDataModel::index(int row, int column, const QModelIndex &parent) const {

    const ObjectDataTree *node = node_from_index(parent);

    //qDebug() << "Creating index for row" << row << "column" << column << "parent" << parent << " node " << node;

    if (!node || column != 0)
        return {};

    if (node->num_nodes() <= row)
        return {};

    const quintptr id = id_of(node->get_node(row).get());
    return id ? createIndex(row, column, id) : QModelIndex();
}

QModelIndex UIDataModel::parent(const QModelIndex &child) const {

    // The tree root has no parent() and is represented by the invalid QModelIndex. A node's
    // row is its key in the parent's children_data_.
    if (!child.isValid())
        return {};

    const ObjectDataTree *node = node_from_index(child);
    if (!node)
        return {};

    const ObjectDataTree *parent_node = node->parent();
    if (!parent_node || !parent_node->parent())
        return {};

    const quintptr parent_id = id_of(parent_node);
    if (!parent_id)
        return {};

    auto p = std::find_if(parent_node->parent()->begin(), parent_node->parent()->end(), [parent_node](const ObjectDataTreePtr &c) {
        return c.get() == parent_node;
    });
    if (p != parent_node->parent()->end())
        return createIndex(std::distance(parent_node->parent()->begin(), p), 0, parent_id);
    return {};
}

QVariant UIDataModel::data(const QModelIndex &index, int role) const {

    // no data ... YET!
    const ObjectDataTree *node = node_from_index(index);
    if (!node || index.column() != 0)
        return {};
    if (!data_roles_.contains(role))
        return {};
    if (!node->has_data_value(role)) {
        auto act = node->get_data_value< caf::actor_addr >(session::actorRole);
        if (act) {
            self()->mail(utility::property_atom_v, role, index.internalId(), as_actor()).send(caf::actor_cast<caf::actor>(*act));
        }
        return {};
    }
    QVariant r = qvariantFromAnyPtr(node->get_data_value(role));
    return r;

}

QVariant UIDataModel::getData(const QModelIndex &index, const QString &role) const {

    const ObjectDataTree *node = node_from_index(index);
    if (!node || index.column() != 0)
        return {};

    const auto p = data_roles_inverse_.find(role);
    if (p == data_roles_inverse_.end())
        return {};
    return qvariantFromAnyPtr(node->get_data_value(p.value()));
}

void UIDataModel::setRoleData(const QModelIndex &index, const QVariant &value, const QString &role) {
    const auto p = data_roles_inverse_.find(role);
    if (p == data_roles_inverse_.end())
        return;
    const int role_id = p.value();
    setData(index, value, role_id);
}   

bool UIDataModel::setData(const QModelIndex &index, const QVariant &value, int role) {
    bool result = false;
    const ObjectDataTree *node = node_from_index(index);
    if (node && node->has_data_value(session::actorRole)) {
        auto actor_addr = node->get_data_value< caf::actor_addr >(session::actorRole);
        caf::actor actor = actor_addr ? caf::actor_cast<caf::actor>(*actor_addr) : caf::actor();
        if (actor) {
            AnyPtr d = anyPtrFromQVariant(value);
            if (d) {
                self()->mail(property_atom_v, role, d).send(actor);
            }
        }
    }
    return false;
}

QModelIndex UIDataModel::searchRecursive(const QVariant &value, const QString &role, const QModelIndex &parent, const int depth) const {

    const auto p = data_roles_inverse_.find(role);
    if (p == data_roles_inverse_.end()) {
        return {};
    }
    const int role_id = p.value();

    const ObjectDataTree *node = node_from_index(parent);
    if (!node)
        return {};

    auto value_ptr = anyPtrFromQVariant(value);

    for (int i = 0; i < node->num_nodes(); ++i) {
        const auto &c = node->get_node(i);
        const auto r = c->get_data_value(role_id);

        try {
            
            if (r && ObjectDataTree::values_equal(r, value_ptr)) {
                auto ii = index(i, 0, parent);
                return ii;
            }
        } catch (const std::exception &err) {
            qDebug() << "Exception while comparing values:" << err.what();
        }
    }
    int num_rows = rowCount(parent);
    if (depth == 0) {
        qDebug() << "Maximum search depth reached " << value << " for role " << num_rows << " " <<role;
        return {};
    }
    for (int row = 0; row < num_rows; ++row) {
        const auto idx = searchRecursive(value, role, index(row, 0, parent), depth-1);
        if (idx.isValid())
            return idx;
    }
    return {};
}

QVariant UIDataModel::getJSON(const QModelIndex &index, const QString &path) const {

    const ObjectDataTree *node = node_from_index(index);
    if (!node)
        return {};

    try {

        scoped_actor sys{system()};
        auto actor = node->get_data_value<caf::actor_addr>(session::actorRole);
        if (!actor)
            return {};
        std::string path_string = StdFromQString(path);
        auto jsn = request_receive<JsonStore>(
            *sys, caf::actor_cast<caf::actor>(*actor), json_store::get_json_atom_v, path_string);
        return mapFromValue(jsn);

    } catch (const std::exception &err) {
        spdlog::debug("Exception in UIDataModel::getJSON: {}", err.what());
    }
    return {};

}
    
bool UIDataModel::canFetchMore(const QModelIndex &parent) const {
    auto result          = false;
    return true;
}

SessionModelRoot::SessionModelRoot(QObject *parent)
    : UIDataModel(parent) {

    SETUP_ROLES(session::SessionRoles)

}

caf::message_handler SessionModelRoot::message_handler() {

    return caf::message_handler {
        [=](event_atom, session::session_atom, caf::actor session) {
            bool session_is_root = session_actor_ == root_actor_;
            session_actor_ = session;
            if (!session_is_root) reload();
            else {
                root_actor_ = session_actor_;
                QString asString = actorToQString(system(), session_actor_);
                if (asString != root_actor_as_string_) {
                    root_actor_as_string_ = asString;
                    emit rootActorChanged();
                }
                set_source_of_data(session_actor_);
            }
        },
        [=](event_atom,
            session::session_request_atom,
            const std::string &,
            const JsonStore &) {
            // ignored event from studio actor
        }
    };
}

void SessionModelRoot::connect_to_studio() {

    auto studio_actor = system().registry().template get<caf::actor>(studio_registry);

    caf::scoped_actor sys{system()};

    try {
        // join studio events, so we know when a new session has been created
        auto studio_events =
            request_receive<caf::actor>(*sys, studio_actor, get_event_group_atom_v);
        request_receive<bool>(*sys, studio_events, broadcast::join_broadcast_atom_v, caf::actor_cast<caf::actor>(self()));
    } catch (const std::exception &err) {
        spdlog::error("Failed to get studio events actor: {}", err.what());
    }

    try {
        session_actor_ = request_receive<caf::actor>(*sys, studio_actor, session::session_atom_v);
        root_actor_ = session_actor_;
        QString asString = actorToQString(system(), session_actor_);
        if (asString != root_actor_as_string_) {
            root_actor_as_string_ = asString;
            emit rootActorChanged();
        }
        set_source_of_data(session_actor_);
    } catch (const std::exception &err) {
        spdlog::error("Failed to get session actor: {}", err.what());
    }
}

void SessionModelRoot::setRootActor(const QString &actor) {

    if (root_actor_as_string_ != actor) {
        root_actor_as_string_ = actor;
        emit rootActorChanged();
        reload();
    }
}

void SessionModelRoot::reload() {

    try {

        root_actor_ = actorFromQString(system(), root_actor_as_string_);
        set_source_of_data(root_actor_);

    } catch (const std::exception &err) {
        spdlog::error("Failed to convert actor from QString: {}", err.what());
    }
}

QString SessionModelRoot::getNextName(const QString &nameTemplate) const {
    QString result = nameTemplate;

    scoped_actor sys{system()};
    try {
        result = QStringFromStd(
            request_receive<std::string>(
                *sys, session_actor_, name_atom_v, StdFromQString(nameTemplate), true));

    } catch (const std::exception &err) {
        spdlog::warn("{} {}", __PRETTY_FUNCTION__, err.what());
    }

    return result;
}

QFuture<bool> SessionModelRoot::importFuture(const QUrl &path, const QVariant &json) {
    auto notify_processing = Notification::ProcessingNotification(
        "Importing Session " + StdFromQString(path.path()));
    auto notification_uuid = notify_processing.uuid();
    anon_mail(utility::notification_atom_v, notify_processing).send(session_actor_);

    return QtConcurrent::run([=]() {
        bool result = false;
        JsonStore js;

        if (json.isNull()) {
            try {
                js = utility::open_session(UriFromQUrl(path));
            } catch (const std::exception &err) {
                auto notify = Notification::WarnNotification(
                    std::string("Import Session Failed - ") + err.what());
                notify.uuid(notification_uuid);
                anon_mail(utility::notification_atom_v, notify).send(session_actor_);
                spdlog::warn("{} {}", __PRETTY_FUNCTION__, err.what());
                return false;
            }
        } else {
            try {
                js = JsonStore(qvariant_to_json(json));
            } catch (const std::exception &err) {
                auto notify = Notification::WarnNotification(
                    std::string("Import Session Failed - ") + err.what());
                notify.uuid(notification_uuid);
                anon_mail(utility::notification_atom_v, notify).send(session_actor_);
                spdlog::warn("{} {}", __PRETTY_FUNCTION__, err.what());
                return false;
            }
        }

        try {
            spdlog::stopwatch sw;
            scoped_actor sys{system()};

            auto session = sys->spawn<session::SessionActor>(js, UriFromQUrl(path));

            request_receive<utility::UuidVector>(
                *sys, session_actor_, session::merge_session_atom_v, session);

            spdlog::info(
                "Session {} merged in {:.3} seconds.", StdFromQString(path.path()), sw);

            result      = true;
            auto notify = Notification::InfoNotification(
                "Import Session Succeeded", std::chrono::seconds(5));
            notify.uuid(notification_uuid);
            anon_mail(utility::notification_atom_v, notify).send(session_actor_);

        } catch (const std::exception &err) {
            auto notify = Notification::WarnNotification(
                std::string("Import Session Failed - ") + err.what());
            notify.uuid(notification_uuid);
            anon_mail(utility::notification_atom_v, notify).send(session_actor_);
            spdlog::warn("{} {}", __PRETTY_FUNCTION__, err.what());
        }

        return result;
    });
}

SessionModelNode::SessionModelNode(QObject *parent)
    : SessionModelRoot(parent) {

    QObject::connect(this, &SessionModelRoot::modelReset, this, &SessionModelNode::doReload);
    init(CafSystemObject::get_actor_system());
    connect_to_studio();
}

caf::message_handler SessionModelNode::message_handler() {

    return (caf::message_handler {
        [=](UuidActor &child_we_searched_for) {

            // In 'reload' we search for a child mode matching the search
            // property value at the given key. If the child node is found
            // we set the source of data to the child node's actor.

            // This allows us to point 'rootActor' at a Playlist node and then
            // search for the 'Media List' named node (which is an immediate
            // child of the playlist) which is the node containing all the 
            // Media items in the playlist.

            set_source_of_data(child_we_searched_for.actor());

        }
    }).or_else(SessionModelRoot::message_handler());
}


void SessionModelNode::setChildSearchPropertyKey(const QString &key) {
    if (child_search_property_key_ != key) {
        child_search_property_key_ = key;
        emit childSearchPropertyKeyChanged();        
        reload();
    }
}

void SessionModelNode::setChildSearchPropertyValue(const QVariant &value) {
    if (child_search_property_value_ != value) {
        child_search_property_value_ = value;
        emit childSearchPropertyValueChanged();
        reload();
    }
}


void SessionModelNode::reload() {

    if (child_search_property_key_.isEmpty() || child_search_property_value_.isNull() || !root_actor_) {
        SessionModelRoot::reload();
        return;
    }

    try {        
        root_actor_ = actorFromQString(system(), root_actor_as_string_);
    } catch (const std::exception &err) {
        spdlog::error("Failed to convert actor from QString: {}", err.what());
        return;
    }

    try {

        // Perform some action when both key and value are set
        AnyPtr searchValue = anyPtrFromQVariant(child_search_property_value_);

        auto p = data_roles_inverse_.find(child_search_property_key_);
        if (p == data_roles_inverse_.end()) {
            throw std::runtime_error("Unknown role: " + child_search_property_key_.toStdString());
        }

        // we get a UuidActor in our message handler in response to this message
        self()->mail(find_children_atom_v, p.value(), searchValue, 2).send(root_actor_);

    } catch (const std::exception &err) {
        spdlog::error("Failed to perform action with child search properties: {}", err.what());
    }
}

QVariant SessionModelNode::getTimelineFullRangeAndLoopRangeAndFPS(const QModelIndex &tindex) {

    QVariant result;
    try {
        const ObjectDataTree *node = node_from_index(tindex);
        if (!node)
            return {};

        caf::actor tactor;
        auto act_addr = node->get_data_value<caf::actor_addr>(session::actorRole);
        if (act_addr)
            tactor = caf::actor_cast<caf::actor>(*act_addr);
        else  {
            auto act = node->get_data_value<caf::actor>(session::actorRole);
            if (act)
                tactor = *act;
        }

        if (!tactor) {
            throw std::runtime_error("Failed to get timeline actor");
        }

        caf::scoped_actor sys(system());
        auto playhead =
            utility::request_receive<utility::UuidActor>(*sys, tactor, playlist::get_playhead_atom_v);
        size_t duration_frames = request_receive<size_t>(
            *sys, playhead.actor(), playhead::duration_frames_atom_v, true);
        int loop_start =
            utility::request_receive<int>(*sys, playhead.actor(), playhead::simple_loop_start_atom_v);
        int loop_end =
            utility::request_receive<int>(*sys, playhead.actor(), playhead::simple_loop_end_atom_v);
        utility::FrameRate rate =
            utility::request_receive<utility::FrameRate>(*sys, tactor, utility::rate_atom_v);

        QVariantList v;
        v.push_back(int(duration_frames));
        v.push_back(int(loop_start));
        v.push_back(int(loop_end));
        v.push_back(rate.to_fps());
        result = v;
    } catch (const std::exception &err) {
        spdlog::warn("{} {}", __PRETTY_FUNCTION__, err.what());
    }
    return result;
}

AttributesModelData::AttributesModelData(QObject *parent)
    : SessionModelRoot(parent) 
{
    data_roles_.clear();
    data_roles_inverse_.clear();
    auto pp = module::Attribute::role_names.begin();
    while (pp != module::Attribute::role_names.end()) {
        data_roles_[pp->first] = pp->second.c_str();
        data_roles_inverse_[pp->second.c_str()] = pp->first;
        ++pp;
    }
    init(CafSystemObject::get_actor_system());
}

void AttributesModelData::setModelDataName(const QString &name) {

    if (group_name_ != name) {

        group_name_ = name;
        emit modelDataNameChanged();

        auto central_models_data_actor =
            system().registry().template get<caf::actor>(global_ui_model_data_registry);

        anon_mail(ui::model_data::watch_model_data_atom_v,
            group_name_.toStdString(),
            as_actor()).send(central_models_data_actor);


    }
}

BookmarksModel::BookmarksModel(QObject *parent)
    : SessionModelNode(parent) {

    // add in the bookmarks specific roles
    SETUP_ROLES(bookmark::BookmarkRoles)

}

BookmarksFilterModel::BookmarksFilterModel(QObject *parent) : QSortFilterProxyModel(parent) {

    connect(
        this, &QSortFilterProxyModel::rowsInserted, this, &BookmarksFilterModel::lengthChanged);
    connect(
        this, &QSortFilterProxyModel::modelReset, this, &BookmarksFilterModel::lengthChanged);
    connect(
        this, &QSortFilterProxyModel::rowsRemoved, this, &BookmarksFilterModel::lengthChanged);


    setDynamicSortFilter(true);
    sort(0, Qt::DescendingOrder);
}

QModelIndex
BookmarksFilterModel::nextBookmark(const int mediaFrame, const QUuid &ownerUuid) const {
    // find last match
    auto result          = QModelIndex();
    auto startedMatching = false;

    for (auto i = 0; i < rowCount(); i++) {
        auto ind = index(i, 0);
        if (ind.isValid()) {
            auto owner      = ind.data(bookmark::ownerRole).toUuid();
            auto startFrame = ind.data(bookmark::startFrameRole).toInt();
            auto endFrame   = ind.data(bookmark::endFrameRole).toInt();

            if (ownerUuid == owner and mediaFrame >= startFrame and mediaFrame <= endFrame) {
                startedMatching = true;
            } else if (not startedMatching and ownerUuid == owner and mediaFrame < startFrame) {
                result = ind;
                break;
            } else if (startedMatching) {
                result = ind;
                break;
            }
        }
    }

    return result;
}

QModelIndex
BookmarksFilterModel::previousBookmark(const int mediaFrame, const QUuid &ownerUuid) const {
    auto result          = QModelIndex();
    auto startedMatching = false;

    for (auto i = rowCount() - 1; i >= 0; i--) {
        auto ind = index(i, 0);

        if (ind.isValid()) {
            auto owner = ind.data(bookmark::ownerRole).toUuid();
            // auto startFrame = ind.data(bookmark::startFrameRole).toInt();
            auto endFrame = ind.data(bookmark::endFrameRole).toInt();

            if (ownerUuid == owner and endFrame < mediaFrame) {
                result = ind;
                break;
            } else if (ownerUuid == owner) {
                startedMatching = true;
            } else if (startedMatching) {
                result = ind;
                break;
            }
        }
    }

    return result;
}


bool BookmarksFilterModel::filterAcceptsRow(
    int source_row, const QModelIndex &source_parent) const {
    bool result = true;

    QModelIndex index = sourceModel()->index(source_row, 0, source_parent);
    auto visible      = sourceModel()->data(index, bookmark::visibleRole).toBool();

    if (not visible and not showHidden_)
        return false;

    auto owner = sourceModel()->data(index, bookmark::ownerRole).toUuid();

    if (StdFromQString(index.data(bookmark::startTimecodeRole).toString()) ==
        "--:--:--:--")
        return false;

    if (!showUserType_.isEmpty()) {
        if (showUserType_ != index.data(bookmark::userTypeRole).toString())
            return false;
    } else {
        if (!index.data(bookmark::userTypeRole).toString().isEmpty())
            return false;
    }

    if (included_categories_.size()) {
        if (!included_categories_.contains(
                index.data(bookmark::categoryRole).toString()))
            return false;
    } else if (excluded_categories_.size()) {
        if (excluded_categories_.contains(
                index.data(bookmark::categoryRole).toString()))
            return false;
    }

    switch (depth_) {
    case 2:
        break;
    case 1:
        result = media_order_.indexOf(owner) != -1;
        break;

    case 0:
    default: {
        qDebug() << "Current media: " << current_media_ << " Owner: " << owner;
        result = (current_media_ == owner);
        }
        break;
    }

    return result;
}

bool BookmarksFilterModel::lessThan(
    const QModelIndex &source_left, const QModelIndex &source_right) const {
    bool result = false;

    if (sortbyCreated_) {

        auto lcr = source_left.data(bookmark::createdEpochRole).toLongLong();
        auto rcr = source_right.data(bookmark::createdEpochRole).toLongLong();
        result   = lcr > rcr;

    } else {

        auto lor = source_left.data(bookmark::ownerRole);
        auto ror = source_right.data(bookmark::ownerRole);

        if (lor == ror) {
            result = source_left.data(bookmark::startTimecodeRole).toString() >
                     source_right.data(bookmark::startTimecodeRole).toString();
        } else {
            auto lors = lor.toUuid();
            auto rors = ror.toUuid();

            result =
                (media_order_.indexOf(lors) > media_order_.indexOf(rors));
        }
    }

    return result;
}

void BookmarksFilterModel::setMediaOrder(const QVariantList &mo) {
    if (mo != media_order_) {
        media_order_ = mo;
        emit mediaOrderChanged();
        invalidateFilter();
    }
}

void BookmarksFilterModel::setDepth(const int value) {
    if (value != depth_) {
        depth_ = value;
        emit depthChanged();
        invalidateFilter();
    }
}

void BookmarksFilterModel::setCurrentMedia(const QVariant &value) {
    auto uuid = value.toUuid();
    if (uuid != current_media_) {
        current_media_ = uuid;
        emit currentMediaChanged();
        invalidateFilter();
    }
}

void BookmarksFilterModel::setShowHidden(const bool value) {
    if (value != showHidden_) {
        showHidden_ = value;
        emit showHiddenChanged();
        invalidateFilter();
    }
}

void BookmarksFilterModel::setShowUserType(const QString &value) {
    if (value != showUserType_) {
        showUserType_ = value;
        emit showUserTypeChanged();
        invalidateFilter();
    }
}

void BookmarksFilterModel::setExcludedCategories(const QStringList value) {
    if (value != excluded_categories_) {
        excluded_categories_ = value;
        emit excludedCategoriesChanged();
        invalidateFilter();
    }
}

void BookmarksFilterModel::setIncludedCategories(const QStringList value) {
    if (value != included_categories_) {
        included_categories_ = value;
        emit includedCategoriesChanged();
        invalidateFilter();
    }
}

void BookmarksFilterModel::setsortbyCreated(const bool value) {
    if (value != sortbyCreated_) {
        sortbyCreated_ = value;
        emit sortbyCreatedChanged();
        invalidateFilter();
    }
}

MediaListFilterModel::MediaListFilterModel(QObject *parent) : super(parent) {
    setDynamicSortFilter(true);
    connect(
        this, &QAbstractItemModel::dataChanged, this,
        [this](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
            if (roles.isEmpty() || roles.contains(session::selectionIndexRole))
                updateSelectedSourceIndexes();
        });
    connect(
        this, &QAbstractItemModel::rowsInserted, this,
        &MediaListFilterModel::updateSelectedSourceIndexes);
    connect(
        this, &QAbstractItemModel::rowsRemoved, this,
        &MediaListFilterModel::updateSelectedSourceIndexes);
    connect(
        this, &QAbstractItemModel::rowsMoved, this,
        &MediaListFilterModel::updateSelectedSourceIndexes);
    connect(
        this, &QAbstractItemModel::layoutChanged, this,
        &MediaListFilterModel::updateSelectedSourceIndexes);
    connect(
        this, &QAbstractItemModel::modelReset, this,
        &MediaListFilterModel::updateSelectedSourceIndexes);
    connect(
        this, &QAbstractProxyModel::sourceModelChanged, this,
        &MediaListFilterModel::updateSelectedSourceIndexes);
}

void MediaListFilterModel::updateSelectedSourceIndexes() {
    QModelIndexList result;
    visible_media_uuids_.clear();
    QVariantList uuids;
    for (int row = 0; row < rowCount(); ++row) {
        const QModelIndex proxy_index = index(row, 0);
        uuids.append(proxy_index.data(session::uuidRole));
        QVariant v = proxy_index.data(session::selectionIndexRole);
        if (v.canConvert<int>() && v.toInt())
            result.append(mapToSource(proxy_index));
    }
    if (selected_source_indexes_ != result) {
        selected_source_indexes_ = result;
        emit selectedSourceIndexesChanged();
    }
    if (visible_media_uuids_ != uuids) {
        visible_media_uuids_ = uuids;
        emit visibleMediaUUIDsChanged();
    }
}

bool MediaListFilterModel::filterAcceptsRow(
    int source_row, const QModelIndex &source_parent) const {

    // return false;
    // surely we never run this if sourceModel is nullptr but check just in case.
    if (search_string_.isEmpty())
        return true;

    // filter in Media items only
    QVariant t = sourceModel()->data(
        sourceModel()->index(source_row, 0, source_parent), session::typeRole);

    if (t.toString() != "Media")
        return false;

    // here we get the mediaDisplayInfoRole data ... this is QList<QList<QVariant>>
    // The outer list is because we have multiple media list panels with independently
    // configured columns of information - one inner list per media list panel
    // The inner list is the data for each column that is shown in the media list
    // panel against each media item
    QVariant v = sourceModel()->data(
        sourceModel()->index(source_row, 0, source_parent),
        session::mediaDisplayInfoRole);


    QList<QVariant> cols = v.toList();
    if (cols.size()) {
        bool match = false;
        // do a string match against any bit of data that can be converted
        // to a string
        for (const auto &col : cols) {
            if (col.toString().contains(search_string_, Qt::CaseInsensitive)) {
                match = true;
                break;
            }
        }
        return match;
    }
    return true;
}

QVariant MediaListFilterModel::getData(const int row, const QString &role) const {

    QModelIndex index = rowToSourceIndex(row);
    if (!index.isValid())
        return QVariant();

    auto mdl = dynamic_cast<UIDataModel *>(sourceModel());
    if (mdl) {
        return mdl->getData(index, role);
    }

    return QVariant();
}


void MediaListFilterModel::setData(const int row, const QVariant &value, const QString &role) const {

    QModelIndex index = rowToSourceIndex(row);
    if (!index.isValid())
        return;

    auto mdl = dynamic_cast<UIDataModel *>(sourceModel());
    if (mdl) {
        mdl->setRoleData(index, value, role);
    }
}


QModelIndex MediaListFilterModel::rowToSourceIndex(const int row) const {

    QModelIndex srcIdx;
    if (row == -1) {
        // last row
        srcIdx   = mapToSource(index(rowCount() - 1, 0));
        // next item
        srcIdx = srcIdx.siblingAtRow(srcIdx.row() + 1);

    } else {
        srcIdx   = mapToSource(index(row, 0));
    }
    return srcIdx;
}

int MediaListFilterModel::sourceIndexToRow(const QModelIndex &idx) const {

    // idx comes from SessionModelUI, which is the sourceModel of OUR sourceModel
    QModelIndex remapped = mapFromSource(idx);
    if (!remapped.isValid())
        return -1;
    return remapped.row();
}

int MediaListFilterModel::getRowWithMatchingUuid(
    const QVariant &uuidValue) const {

    for (int i = 0; i < rowCount(); ++i) {
        QModelIndex srcIdx = rowToSourceIndex(i);
        if (srcIdx.isValid() && srcIdx.model()->data(srcIdx, session::uuidRole) == uuidValue) {
            return i;
        }
    }
    return -1;
}
