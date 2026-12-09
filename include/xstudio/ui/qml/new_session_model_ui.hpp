#pragma once

#include <unordered_map>

#include <caf/all.hpp>
#include <caf/io/all.hpp>

CAF_PUSH_WARNINGS
#include <QFuture>
#include <QList>
#include <QUuid>
#include <QVariantList>
#include <QQmlExtensionPlugin>
#include <QAbstractItemModel>
CAF_POP_WARNINGS

#include "xstudio/ui/qml/helper_ui.hpp"
#include "xstudio/utility/xstudio_actor.hpp"

namespace xstudio::ui::qml {

class XsQmlPropertyMap : public QQmlPropertyMap {
    Q_OBJECT
public:
    XsQmlPropertyMap(QObject *parent = nullptr) : QQmlPropertyMap(parent) {}

    Q_INVOKABLE void setPropertyFromBackend(const QString &key, const QVariant &value) {
        from_backend_ = true;
        setProperty(key.toStdString().c_str(), value);
        from_backend_ = false;
    }

protected:
    bool from_backend_ = false;

    QVariant updateValue(const QString &key, const QVariant &_value) override {        
        if (!from_backend_ && _value != value(key)) {
            emit updateValueRequest(key, _value);
        } else {
          QQmlPropertyMap::updateValue(key, _value);
          return _value;
        }
        return value(key);
    }

    Q_SIGNALS:
        void updateValueRequest(const QString &key, const QVariant &value);
};

/*
UIDataModel class.

We derive from QAbstractItemModelto expose our simple database data in
a tree-like structure that can be used to instance QML elements
efficiently and recursively and is the recommended way to display lists,
tables and trees of data in the xSTUDIO UI (and QML in general).

This class is also a caf::actor / QObject mixin. This means that it
can send and receive CAF messages to interact with other components of
xSTUDIO. The limitation of the Qt 'mixin' approach is that the CAF
messages are received via the Qt event loop. Thus the message handlers
are always executed in the main Qt UI event loop(s) rather than the CAF
actor system threadpool. We need to keep that in mind when processing

There are special QML types that are used to build a UI from a
QtAbstractItemModel. Typically ListView and Repeater and their
derivatives. Refer to the Qt docs for more information as well as the
demo QML code that is part of this project.

*/
class UIDataModel : public caf::mixin::actor_object<QAbstractItemModel> {

    Q_OBJECT

    Q_PROPERTY(int length READ length NOTIFY lengthChanged)
    Q_PROPERTY(QQmlPropertyMap *values READ values NOTIFY valuesChanged)

  public:

    using super = caf::mixin::actor_object<QAbstractItemModel>;

    UIDataModel(QObject *parent = nullptr);
    ~UIDataModel() override = default;

    void init(caf::actor_system &system);

    [[nodiscard]] caf::actor_system &system() const {
        return const_cast<caf::actor_companion *>(self())->home_system();
    }

    /* These pure virtual methods from QAbstractItemModel need to be overriden*/
    [[nodiscard]] int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] bool hasChildren(const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] QModelIndex
    index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] QModelIndex parent(const QModelIndex &child) const override;
    [[nodiscard]] QVariant
    data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] bool canFetchMore(const QModelIndex &parent) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override { return data_roles_; }

    // When roleData is set in QML, this method is invoked
    [[nodiscard]] bool
    setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;

    Q_INVOKABLE void setRoleData(const QModelIndex &index, const QVariant &value, const QString &role);
  
    Q_INVOKABLE QVariant getData(const QModelIndex &index, const QString &role) const;

    Q_INVOKABLE QModelIndex searchRecursive(const QVariant &value, const QString &role, const QModelIndex &parent = QModelIndex(), const int depth = 10) const;

    Q_INVOKABLE QVariant getJSON(const QModelIndex &index, const QString &path) const;

    [[nodiscard]] int length() const { return rowCount(); }
    [[nodiscard]] QQmlPropertyMap * values() const { return static_cast<QQmlPropertyMap *>(values_); }

  private slots:

    void handleUpdateValueRequest(const QString &key, const QVariant &value);

  signals:

    void lengthChanged();
    void rootIndexChanged();
    void valuesChanged();

  protected:

    virtual caf::message_handler message_handler() { return caf::message_handler(); }

    virtual void set_source_of_data(caf::actor source);

    // Replaces the whole tree. The model takes (shared) ownership of the nodes.
    void set_root(const utility::ObjectDataTreePtr &root);

  protected:

    caf::message_handler core_message_handler();

    // QModelIndex::internalId() is a never-reused id from nodes_by_id_, not a pointer, so a
    // stale index can never resolve to a freed (or address-recycled) node.
    [[nodiscard]] const utility::ObjectDataTree *node_from_index(const QModelIndex &index) const;
    [[nodiscard]] quintptr id_of(const utility::ObjectDataTree *node) const;
    void register_subtree(const utility::ObjectDataTree *node);
    // Call for every subtree removed, inside beginRemoveRows/endRemoveRows.
    void unregister_subtree(const utility::ObjectDataTree *node);

    utility::ObjectDataTreePtr root_;
    utility::ObjectDataTreePtr test_root_;
    
    std::unordered_map<quintptr, const utility::ObjectDataTree *> nodes_by_id_;
    std::unordered_map<const utility::ObjectDataTree *, quintptr> ids_by_node_;
    quintptr next_id_ = 1;
    QHash<int, QByteArray> data_roles_;
    QMap<QString, int> data_roles_inverse_;
    XsQmlPropertyMap *values_ = nullptr;
    caf::actor source_of_data_;
    bool is_versions_list_ = {false};
};

class SessionModelRoot : public UIDataModel {

    Q_OBJECT

  Q_PROPERTY(QString rootActor READ rootActor WRITE setRootActor NOTIFY rootActorChanged)

  public:

    using super = UIDataModel;

    SessionModelRoot(QObject *parent = nullptr);
    ~SessionModelRoot() override = default;

    [[nodiscard]] QString rootActor() const { return root_actor_as_string_; }
    void setRootActor(const QString &actor);

    Q_INVOKABLE QString getNextName(const QString &nameTemplate) const;
    Q_INVOKABLE QFuture<bool> importFuture(const QUrl &path, const QVariant &json);
    Q_INVOKABLE bool import(const QUrl &path, const QVariant &json) {
        return importFuture(path, json).result();
    }

  signals:

    void rootActorChanged();

  protected:

    caf::message_handler message_handler() override;
    virtual void reload();
    void connect_to_studio();

    caf::actor session_actor_;
    caf::actor root_actor_;
    QString root_actor_as_string_;

  private:

};

class SessionModelNode : public SessionModelRoot {

  Q_OBJECT

  Q_PROPERTY(QString childSearchPropertyKey READ childSearchPropertyKey WRITE setChildSearchPropertyKey NOTIFY childSearchPropertyKeyChanged)
  Q_PROPERTY(QVariant childSearchPropertyValue READ childSearchPropertyValue WRITE setChildSearchPropertyValue NOTIFY childSearchPropertyValueChanged)

  public:

    using super = SessionModelRoot;

    SessionModelNode(QObject *parent = nullptr);
    ~SessionModelNode() override = default;

    [[nodiscard]] QString childSearchPropertyKey() const { return child_search_property_key_; }
    [[nodiscard]] QVariant childSearchPropertyValue() const { return child_search_property_value_; }

    void setChildSearchPropertyKey(const QString &key);
    void setChildSearchPropertyValue(const QVariant &value);

    Q_INVOKABLE QVariant getTimelineFullRangeAndLoopRangeAndFPS(const QModelIndex &index);

  protected:

    caf::message_handler message_handler() override;

    void reload() override;

  signals:

    void childSearchPropertyKeyChanged();
    void childSearchPropertyValueChanged();

  public Q_SLOTS:

    void doReload() { reload(); }

  private:

    QString child_search_property_key_;
    QVariant child_search_property_value_;

};

class AttributesModelData : public SessionModelRoot {

  Q_OBJECT

  Q_PROPERTY(QString modelDataName READ modelDataName WRITE setModelDataName NOTIFY modelDataNameChanged)

  public:
  
    using super = SessionModelRoot;

    AttributesModelData(QObject *parent = nullptr);
    ~AttributesModelData() override = default;

    [[nodiscard]] QString modelDataName() const { return group_name_; }

    void setModelDataName(const QString &name);

  protected:

  signals:

    void modelDataNameChanged();

  private:

    QString group_name_;

};

class BookmarksModel : public SessionModelNode {

Q_OBJECT

  public:

    using super = SessionModelNode;

    BookmarksModel(QObject *parent = nullptr);
    ~BookmarksModel() override = default;

  signals:

  private:

};

class BookmarksFilterModel : public QSortFilterProxyModel {
    Q_OBJECT

    Q_PROPERTY(
        QVariantList mediaOrder READ mediaOrder WRITE setMediaOrder NOTIFY mediaOrderChanged)
    Q_PROPERTY(
        QVariant currentMedia READ currentMedia WRITE setCurrentMedia NOTIFY
            currentMediaChanged)

    Q_PROPERTY(int depth READ depth WRITE setDepth NOTIFY depthChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)
    Q_PROPERTY(
        QString showUserType READ showUserType WRITE setShowUserType NOTIFY showUserTypeChanged)
    Q_PROPERTY(
        QStringList excludedCategories READ excludedCategories WRITE setExcludedCategories
            NOTIFY excludedCategoriesChanged)
    Q_PROPERTY(
        QStringList includedCategories READ includedCategories WRITE setIncludedCategories
            NOTIFY includedCategoriesChanged)
    Q_PROPERTY(
        bool sortbyCreated READ sortbyCreated WRITE setsortbyCreated NOTIFY
            sortbyCreatedChanged)
    Q_PROPERTY(int length READ length NOTIFY lengthChanged)


  public:
    BookmarksFilterModel(QObject *parent = nullptr);

    Q_INVOKABLE [[nodiscard]] QModelIndex
    nextBookmark(const int mediaFrame, const QUuid &ownerUuid) const;

    Q_INVOKABLE [[nodiscard]] QModelIndex
    previousBookmark(const int mediaFrame, const QUuid &ownerUuid) const;

    [[nodiscard]] QVariantList mediaOrder() const { return media_order_; }
    [[nodiscard]] int depth() const { return depth_; }
    [[nodiscard]] QVariant currentMedia() const { return QVariant::fromValue(current_media_); }
    [[nodiscard]] bool showHidden() const { return showHidden_; }
    [[nodiscard]] QString showUserType() const { return showUserType_; }
    [[nodiscard]] QStringList excludedCategories() const { return excluded_categories_; }
    [[nodiscard]] QStringList includedCategories() const { return included_categories_; }
    [[nodiscard]] bool sortbyCreated() const { return sortbyCreated_; }
    [[nodiscard]] int length() const { return rowCount(); }

    void setMediaOrder(const QVariantList &mo);
    void setDepth(const int value);
    void setCurrentMedia(const QVariant &value);
    void setShowHidden(const bool value);
    void setShowUserType(const QString &value);
    void setExcludedCategories(const QStringList value);
    void setIncludedCategories(const QStringList value);
    void setsortbyCreated(const bool value);

    Q_INVOKABLE bool
    removeRows(int row, int count, const QModelIndex &parent = QModelIndex()) override {
        return QSortFilterProxyModel::removeRows(row, count, parent);
    }
    [[nodiscard]] QModelIndex
    index(int row, int column, const QModelIndex &parent = QModelIndex()) const override {
        return QSortFilterProxyModel::index(row, column, parent);
    }


  protected:
    [[nodiscard]] bool
    filterAcceptsRow(int source_row, const QModelIndex &source_parent) const override;
    [[nodiscard]] bool
    lessThan(const QModelIndex &source_left, const QModelIndex &source_right) const override;

  signals:
    void mediaOrderChanged();
    void depthChanged();
    void lengthChanged();
    void currentMediaChanged();
    void showHiddenChanged();
    void showUserTypeChanged();
    void excludedCategoriesChanged();
    void includedCategoriesChanged();
    void sortbyCreatedChanged();

  private:
    QVariantList media_order_;
    QUuid current_media_;
    int depth_{0};
    bool showHidden_{false};
    QString showUserType_;
    QStringList excluded_categories_;
    QStringList included_categories_;
    bool sortbyCreated_{false};
};

class MediaListFilterModel : public QSortFilterProxyModel {

    Q_OBJECT

    Q_PROPERTY(
        QString searchString READ searchString WRITE setSearchString NOTIFY searchStringChanged)
    Q_PROPERTY(QModelIndexList selectedSourceIndexes READ selectedSourceIndexes NOTIFY
                   selectedSourceIndexesChanged)

    Q_PROPERTY(QVariantList visibleMediaUUIDs READ visibleMediaUUIDs NOTIFY
                   visibleMediaUUIDsChanged)

  public:
    using super = QSortFilterProxyModel;

    MediaListFilterModel(QObject *parent = nullptr);

    [[nodiscard]] const QString &searchString() const { return search_string_; }
    [[nodiscard]] QModelIndexList selectedSourceIndexes() const { return selected_source_indexes_; }
    [[nodiscard]] QVariantList visibleMediaUUIDs() const { return visible_media_uuids_; }

    void setSearchString(const QString &ss) {
        if (ss != search_string_) {
            search_string_ = ss;
            emit searchStringChanged();
            invalidateFilter();
        }
    }

    [[nodiscard]] QHash<int, QByteArray> roleNames() const override {
        if (!sourceModel())
            return QHash<int, QByteArray>();
        return sourceModel()->roleNames();
    }

    Q_INVOKABLE void setData(const int row, const QVariant &value, const QString &role) const;

    Q_INVOKABLE QVariant getData(const int row, const QString &role) const;

    Q_INVOKABLE [[nodiscard]] QModelIndex rowToSourceIndex(const int row) const;

    Q_INVOKABLE [[nodiscard]] int sourceIndexToRow(const QModelIndex &) const;

    Q_INVOKABLE [[nodiscard]] int
    getRowWithMatchingUuid(const QVariant &uuidValue) const;

  protected:
    [[nodiscard]] bool
    filterAcceptsRow(int source_row, const QModelIndex &source_parent) const override;

  protected slots:

    void updateSelectedSourceIndexes();

  signals:
    void searchStringChanged();
    void selectedSourceIndexesChanged();
    void visibleMediaUUIDsChanged();

  private:
    QString search_string_;
    QModelIndexList selected_source_indexes_;
    QVariantList visible_media_uuids_;
};

} // namespace xstudio::ui::qml