#include "bridge/dsBridgeDatabase.h"
#include "settings/dsSettings.h"

namespace dsqt::bridge {

DatabaseRecord DatabaseContent::getPlatform() const {
    const QString platformUid = Settings::find<QString>("app_settings", "platform.id", "");
    return find(platformUid);
}

DatabaseRecord DatabaseContent::getPlatform(const QString& typeName) const {
    for (const QString& platformUid : m_platforms) {
        DatabaseRecord platform = find(platformUid);
        if (platform.value("type_name", "") == typeName) return platform;
    }
    return {};
}

DatabaseRecord DatabaseContent::getCurrentEvent(const QDateTime& localDateTime) const {
    DatabaseRecordList records = events();
    filterEvents(records, getPlatform()); // Does nothing if no platform is configured.
    filterEvents(records, localDateTime);
    sortEvents(records, localDateTime);
    if (!records.isEmpty()) return records.front();
    return {};
}

QDateTime DatabaseContent::nextChange(const QDateTime& localDateTime) const {
    DatabaseRecordList records = events();
    filterEvents(records, getPlatform()); // Does nothing if no platform is configured.
    return nextEventChange(records, localDateTime);
}

} // namespace dsqt::bridge
