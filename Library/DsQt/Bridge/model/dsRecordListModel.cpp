#include "model/dsRecordListModel.h"

namespace dsqt::model {

DsRecordListModel::DsRecordListModel(QObject* parent)
    : DiffListModel(parent) {}

DsRecordListModel::DsRecordListModel(const QStringList& fields, QObject* parent)
    : DiffListModel(parent) {
    setFields(fields);
}

void DsRecordListModel::setFields(const QStringList& fields) {
    // "uid" and "record" are always there; ignore them and duplicates.
    QStringList cleaned;
    for (const QString& field : fields) {
        if (field.isEmpty() || field == QLatin1String("uid") || field == QLatin1String("record") ||
            cleaned.contains(field))
            continue;
        cleaned.append(field);
    }
    if (cleaned == m_fields) return;

    // The roles change, so views have to start over.
    beginResetModel();
    m_fields = cleaned;
    endResetModel();
    emit fieldsChanged();
}

void DsRecordListModel::setRecords(const bridge::DatabaseRecordList& records) {
    const int before = count();
    applyDiff(
        m_records, records, [](const bridge::DatabaseRecord& record) { return record.uid(); },
        [this](const bridge::DatabaseRecord& current, const bridge::DatabaseRecord& next) {
            QList<int> roles;
            if (current == next) return roles;
            roles.append(RecordRole);
            for (qsizetype i = 0; i < m_fields.size(); ++i) {
                if (current.value(m_fields[i]) != next.value(m_fields[i])) roles.append(FirstFieldRole + int(i));
            }
            return roles;
        });
    if (count() != before) emit countChanged();
}

QVariantMap DsRecordListModel::get(int row) const {
    if (row < 0 || row >= m_records.size()) return {};
    QVariantMap result;
    const auto  names = roleNames();
    for (auto it = names.cbegin(); it != names.cend(); ++it)
        result.insert(QString::fromUtf8(it.value()), value(m_records[row], it.key()));
    return result;
}

int DsRecordListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant DsRecordListModel::data(const QModelIndex& index, int role) const {
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) return {};
    return value(m_records[index.row()], role);
}

QHash<int, QByteArray> DsRecordListModel::roleNames() const {
    QHash<int, QByteArray> names{{UidRole, "uid"}, {RecordRole, "record"}};
    for (qsizetype i = 0; i < m_fields.size(); ++i)
        names.insert(FirstFieldRole + int(i), m_fields[i].toUtf8());
    return names;
}

QVariant DsRecordListModel::value(const bridge::DatabaseRecord& record, int role) const {
    if (role == UidRole) return record.uid();
    if (role == RecordRole) return QVariant::fromValue(static_cast<const QVariantHash&>(record));
    const qsizetype field = role - FirstFieldRole;
    if (field >= 0 && field < m_fields.size()) return record.value(m_fields[field]);
    return {};
}

} // namespace dsqt::model
