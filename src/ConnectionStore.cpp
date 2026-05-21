#include "ConnectionStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

QString ConnectionProfile::displayName() const
{
    if (!name.trimmed().isEmpty()) {
        return name;
    }
    return QString("%1@%2").arg(username, host);
}

ConnectionStore::ConnectionStore(QObject* parent)
    : QObject(parent)
{
}

bool ConnectionStore::load(QString* error)
{
    profiles_.clear();

    QFile file(storagePath());
    if (!file.exists()) {
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }

    const auto doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        if (error) {
            *error = "连接存储 JSON 无效。";
        }
        return false;
    }

    const auto array = doc.object().value("connections").toArray();
    for (const auto& value : array) {
        const auto obj = value.toObject();
        ConnectionProfile profile;
        profile.id = obj.value("id").toString();
        profile.name = obj.value("name").toString();
        profile.protocol = obj.value("protocol").toString("sftp").toLower();
        profile.host = obj.value("host").toString();
        profile.port = obj.value("port").toInt(profile.protocol == "ftp" ? 21 : 22);
        profile.username = obj.value("username").toString();
        profile.encryptedPassword = obj.value("password").toString();
        profile.remoteRoot = obj.value("remoteRoot").toString("/");
        if (!profile.id.isEmpty() && !profile.host.isEmpty()) {
            profiles_.push_back(profile);
        }
    }

    return true;
}

bool ConnectionStore::save(QString* error) const
{
    QDir dir(QFileInfo(storagePath()).absolutePath());
    if (!dir.exists() && !dir.mkpath(".")) {
        if (error) {
            *error = "无法创建应用数据目录。";
        }
        return false;
    }

    QJsonArray array;
    for (const auto& profile : profiles_) {
        QJsonObject obj;
        obj.insert("id", profile.id);
        obj.insert("name", profile.name);
        obj.insert("protocol", profile.protocol);
        obj.insert("host", profile.host);
        obj.insert("port", profile.port);
        obj.insert("username", profile.username);
        obj.insert("password", profile.encryptedPassword);
        obj.insert("remoteRoot", profile.remoteRoot);
        array.push_back(obj);
    }

    QJsonObject root;
    root.insert("connections", array);

    QFile file(storagePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return true;
}

QVector<ConnectionProfile> ConnectionStore::profiles() const
{
    return profiles_;
}

void ConnectionStore::upsert(ConnectionProfile profile)
{
    if (profile.id.isEmpty()) {
        profile.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    for (auto& existing : profiles_) {
        if (existing.id == profile.id) {
            existing = profile;
            return;
        }
    }
    profiles_.push_back(profile);
}

void ConnectionStore::removeById(const QString& id)
{
    profiles_.erase(std::remove_if(profiles_.begin(), profiles_.end(), [&](const ConnectionProfile& profile) {
        return profile.id == id;
    }), profiles_.end());
}

ConnectionProfile ConnectionStore::findById(const QString& id) const
{
    for (const auto& profile : profiles_) {
        if (profile.id == id) {
            return profile;
        }
    }
    return {};
}

QString ConnectionStore::protectPassword(const QString& password)
{
    if (password.isEmpty()) {
        return {};
    }

#ifdef Q_OS_WIN
    const QByteArray clear = password.toUtf8();
    DATA_BLOB input;
    input.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(clear.constData()));
    input.cbData = static_cast<DWORD>(clear.size());

    DATA_BLOB output;
    if (CryptProtectData(&input, L"RainShell", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)) {
        QByteArray protectedBytes(reinterpret_cast<const char*>(output.pbData), static_cast<int>(output.cbData));
        LocalFree(output.pbData);
        return "dpapi:" + QString::fromLatin1(protectedBytes.toBase64());
    }
#endif

    return "plain64:" + QString::fromLatin1(password.toUtf8().toBase64());
}

QString ConnectionStore::unprotectPassword(const QString& payload)
{
    if (payload.isEmpty()) {
        return {};
    }

#ifdef Q_OS_WIN
    if (payload.startsWith("dpapi:")) {
        QByteArray protectedBytes = QByteArray::fromBase64(payload.mid(6).toLatin1());
        DATA_BLOB input;
        input.pbData = reinterpret_cast<BYTE*>(protectedBytes.data());
        input.cbData = static_cast<DWORD>(protectedBytes.size());

        DATA_BLOB output;
        if (CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)) {
            QByteArray clear(reinterpret_cast<const char*>(output.pbData), static_cast<int>(output.cbData));
            LocalFree(output.pbData);
            return QString::fromUtf8(clear);
        }
    }
#endif

    if (payload.startsWith("plain64:")) {
        return QString::fromUtf8(QByteArray::fromBase64(payload.mid(8).toLatin1()));
    }
    return {};
}

QString ConnectionStore::storagePath() const
{
    const auto base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(base).filePath("connections.json");
}
