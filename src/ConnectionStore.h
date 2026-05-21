#pragma once

#include <QObject>
#include <QString>
#include <QVector>

struct ConnectionProfile {
    QString id;
    QString name;
    QString protocol = "sftp";
    QString host;
    int port = 22;
    QString username;
    QString encryptedPassword;
    QString remoteRoot = "/";

    QString displayName() const;
};

class ConnectionStore final : public QObject {
    Q_OBJECT

public:
    explicit ConnectionStore(QObject* parent = nullptr);

    bool load(QString* error = nullptr);
    bool save(QString* error = nullptr) const;

    QVector<ConnectionProfile> profiles() const;
    void upsert(ConnectionProfile profile);
    void removeById(const QString& id);
    ConnectionProfile findById(const QString& id) const;

    static QString protectPassword(const QString& password);
    static QString unprotectPassword(const QString& payload);

private:
    QString storagePath() const;

    QVector<ConnectionProfile> profiles_;
};
