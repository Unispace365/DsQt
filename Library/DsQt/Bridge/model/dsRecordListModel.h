#ifndef DSRECORDLISTMODEL_H
#define DSRECORDLISTMODEL_H

#include "bridge/dsBridgeDatabase.h"
#include "model/dsDiffListModel.h"

#include <QQmlEngine>
#include <QStringList>
#include <QVariantMap>

namespace dsqt::model {

/**
 * @brief A list model of Bridge records, for QML views.
 *
 * Exposes a list of bridge::DatabaseRecord to QML. Every key in `fields` becomes a role with the same name, next to two
 * fixed roles: `uid` (the record's uid) and `record` (the complete record, as a JavaScript object).
 *
 * Fill it from C++ with setRecords() whenever Bridge has new data. The model compares the new list with the current one
 * by uid (see DiffListModel), so views keep the delegates of unchanged records and can animate inserts, removals and
 * moves. The same record may appear more than once.
 *
 * @code
 * // C++: a presenter that exposes the slides of a playlist.
 * PlaylistPresenter::PlaylistPresenter(QObject* parent)
 *     : QObject(parent)
 *     , m_slides({"record_name", "type_name", "duration", "background_media"}, this) {
 *     connect(&bridge::DsQmlBridge::instance(), &bridge::DsQmlBridge::databaseChanged, this, [this] {
 *         const auto& db = bridge::DsQmlBridge::instance().database();
 *         m_slides.setRecords(db.find(db.find(m_playlistUid).childUids()));
 *     });
 * }
 * @endcode
 * @code
 * // QML
 * ListView {
 *     model: presenter.slides
 *     delegate: Text {
 *         required property string record_name
 *         text: record_name
 *     }
 * }
 * @endcode
 *
 * Role names are only usable as required properties if they are valid QML identifiers. Fields of a type without app
 * keys are stored under their field id, which can start with a digit; read those through the `record` role.
 */
class DsRecordListModel : public DiffListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(DsRecordListModel)
    QML_UNCREATABLE("DsRecordListModel is filled from C++. Expose it as a property.")

    /// The record fields that are available as roles, next to "uid" and "record". Changing them resets the model.
    Q_PROPERTY(QStringList fields READ fields WRITE setFields NOTIFY fieldsChanged FINAL)
    /// The number of records.
    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)

  public:
    enum Role { UidRole = Qt::UserRole + 1, RecordRole, FirstFieldRole };
    Q_ENUM(Role)

    explicit DsRecordListModel(QObject* parent = nullptr);
    explicit DsRecordListModel(const QStringList& fields, QObject* parent = nullptr);

    QStringList fields() const { return m_fields; }
    void        setFields(const QStringList& fields);

    /// Returns the current records.
    const bridge::DatabaseRecordList& records() const { return m_records; }
    /// Replaces the records. Only the signals that describe the actual difference are emitted; records are matched by
    /// uid. A record whose fields changed gets a dataChanged() for the changed field roles and the `record` role.
    void setRecords(const bridge::DatabaseRecordList& records);

    int count() const { return int(m_records.size()); }

    /// Returns all roles of the record at the specified row, by role name. Returns an empty map for an invalid row.
    Q_INVOKABLE QVariantMap get(int row) const;

    int                    rowCount(const QModelIndex& parent = {}) const override;
    QVariant               data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

  signals:
    void fieldsChanged();
    void countChanged();

  private:
    QVariant value(const bridge::DatabaseRecord& record, int role) const;

    QStringList                m_fields;
    bridge::DatabaseRecordList m_records;
};

} // namespace dsqt::model

#endif // DSRECORDLISTMODEL_H
