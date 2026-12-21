#include "fennec/platform/audio_route.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include "fennec/platform/audio_endpoints.h"

namespace fennec::platform {

AudioOutputRouter::AudioOutputRouter(QString state_path) : state_path_(std::move(state_path)) {}

bool AudioOutputRouter::apply(const QString& target_id, QString* error) {
    if (target_id.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("target endpoint is empty");
        return false;
    }
    const QString current = defaultRenderEndpointId();
    if (current.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("cannot read default render endpoint");
        return false;
    }
    if (current.compare(target_id, Qt::CaseInsensitive) == 0) return true;

    if (!writeState(current, target_id, error)) return false;

    QString switch_error;
    if (!setDefaultRenderEndpoint(target_id, &switch_error)) {
        setDefaultRenderEndpoint(current, nullptr);  // best-effort rollback
        clearState();
        if (error != nullptr) *error = switch_error;
        return false;
    }

    const QString after = defaultRenderEndpointId();
    if (after.compare(target_id, Qt::CaseInsensitive) != 0) {
        setDefaultRenderEndpoint(current, nullptr);
        clearState();
        if (error != nullptr) {
            *error = QStringLiteral("default endpoint did not change (readback mismatch)");
        }
        return false;
    }
    return true;
}

bool AudioOutputRouter::restore(QString* error) {
    QString previous;
    QString target;
    if (!readState(&previous, &target)) return false;  // no active state

    const QString current = defaultRenderEndpointId();
    if (current.compare(target, Qt::CaseInsensitive) == 0) {
        QString switch_error;
        if (!setDefaultRenderEndpoint(previous, &switch_error)) {
            if (error != nullptr) *error = switch_error;
            return false;  // keep state for a later retry
        }
        const QString after = defaultRenderEndpointId();
        if (after.compare(previous, Qt::CaseInsensitive) != 0) {
            if (error != nullptr) {
                *error = QStringLiteral("restore readback mismatch (current=%1)").arg(after);
            }
            return false;
        }
    }
    // Either restored, or the user changed the default: do not steal it, just clear state.
    clearState();
    return true;
}

bool AudioOutputRouter::recoverStale(QString* error) { return restore(error); }

bool AudioOutputRouter::isApplied() const {
    QString previous;
    QString target;
    if (!readState(&previous, &target)) return false;
    const QString current = defaultRenderEndpointId();
    return current.compare(target, Qt::CaseInsensitive) == 0;
}

QString AudioOutputRouter::previousId() const {
    QString previous;
    QString target;
    readState(&previous, &target);
    return previous;
}

QString AudioOutputRouter::targetId() const {
    QString previous;
    QString target;
    readState(&previous, &target);
    return target;
}

bool AudioOutputRouter::writeState(const QString& previous, const QString& target,
                                   QString* error) {
    const QFileInfo info(state_path_);
    if (!info.dir().exists() && !QDir().mkpath(info.absolutePath())) {
        if (error != nullptr) *error = QStringLiteral("cannot create state directory");
        return false;
    }
    QJsonObject object;
    object.insert(QStringLiteral("previous"), previous);
    object.insert(QStringLiteral("target"), target);
    const QByteArray data = QJsonDocument(object).toJson(QJsonDocument::Compact);
    QFile file(state_path_);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error != nullptr) *error = QStringLiteral("cannot write route state file");
        return false;
    }
    const bool ok = file.write(data) == data.size();
    file.close();
    if (!ok && error != nullptr) *error = QStringLiteral("short write on route state file");
    return ok;
}

bool AudioOutputRouter::clearState() {
    QFile::remove(state_path_);
    return true;
}

bool AudioOutputRouter::readState(QString* previous, QString* target) const {
    QFile file(state_path_);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) return false;
    const auto doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return false;
    const auto object = doc.object();
    const QString prev = object.value(QStringLiteral("previous")).toString();
    const QString tgt = object.value(QStringLiteral("target")).toString();
    if (prev.isEmpty() || tgt.isEmpty()) return false;
    if (previous != nullptr) *previous = prev;
    if (target != nullptr) *target = tgt;
    return true;
}

}  // namespace fennec::platform