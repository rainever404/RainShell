#pragma once

#include "ConnectionStore.h"

#include <QObject>
#include <QString>
#include <QVector>

struct RemoteEntry {
    QString name;
    QString path;
    bool directory = false;
    qint64 size = -1;
    QString raw;
};

class RemoteFileClient final : public QObject {
    Q_OBJECT

public:
    explicit RemoteFileClient(QObject* parent = nullptr);
    ~RemoteFileClient() override;

    QVector<RemoteEntry> listDirectory(const ConnectionProfile& profile, const QString& remotePath, QString* error = nullptr);
    bool downloadFile(const ConnectionProfile& profile, const QString& remotePath, const QString& localPath, QString* error = nullptr);
    bool uploadFile(const ConnectionProfile& profile, const QString& localPath, const QString& remotePath, QString* error = nullptr);

    static QString joinRemotePath(const QString& directory, const QString& name);

private:
    QVector<RemoteEntry> listDirectoryWithWinScp(const ConnectionProfile& profile, const QString& remotePath, QString* error = nullptr);
    QVector<RemoteEntry> listDirectoryWithSsh(const ConnectionProfile& profile, const QString& remotePath, QString* error = nullptr);
    bool downloadFileWithWinScp(const ConnectionProfile& profile, const QString& remotePath, const QString& localPath, QString* error = nullptr);
    bool uploadFileWithWinScp(const ConnectionProfile& profile, const QString& localPath, const QString& remotePath, QString* error = nullptr);
    bool runWinScp(const ConnectionProfile& profile, const QStringList& commands, QString* output, QString* error) const;
    QString winScpExecutable() const;
    QString winScpSessionUrl(const ConnectionProfile& profile) const;
    QString quoteWinScpArg(const QString& value) const;
    QString decodeProcessOutput(const QByteArray& bytes) const;
    QString cleanWinScpOutput(const QString& text, const QStringList& commands, const ConnectionProfile& profile) const;
    QString extractWinScpHostKey(const QString& text) const;
    QStringList applyWinScpHostKey(const QStringList& commands, const QString& hostKey) const;
    QString plinkExecutable() const;
    QString probeSshHostKey(const ConnectionProfile& profile) const;
    QString sshQuote(const QString& value) const;

    QString buildUrl(const ConnectionProfile& profile, const QString& remotePath) const;
    void applyCommonOptions(void* curlHandle, const ConnectionProfile& profile, const QByteArray& url, const QByteArray& password, char* errorBuffer) const;
};
