#include "RemoteFileClient.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringConverter>
#include <QUrl>

#include <algorithm>
#include <curl/curl.h>
#include <mutex>

namespace {

std::once_flag curlInitFlag;

size_t writeToByteArray(char* ptr, size_t size, size_t nmemb, void* userdata)
{
    auto* buffer = static_cast<QByteArray*>(userdata);
    const auto total = static_cast<qsizetype>(size * nmemb);
    buffer->append(ptr, total);
    return size * nmemb;
}

size_t writeToFile(char* ptr, size_t size, size_t nmemb, void* userdata)
{
    auto* file = static_cast<QFile*>(userdata);
    const auto total = static_cast<qint64>(size * nmemb);
    return static_cast<size_t>(file->write(ptr, total));
}

size_t readFromFile(char* ptr, size_t size, size_t nmemb, void* userdata)
{
    auto* file = static_cast<QFile*>(userdata);
    const auto maxRead = static_cast<qint64>(size * nmemb);
    const auto bytesRead = file->read(ptr, maxRead);
    return bytesRead > 0 ? static_cast<size_t>(bytesRead) : 0;
}

QString normalizeRemotePath(QString path)
{
    path = path.trimmed();
    if (path.isEmpty()) {
        return "/";
    }
    path.replace('\\', '/');
    if (!path.startsWith('/')) {
        path.prepend('/');
    }
    return path;
}

QVector<RemoteEntry> parseListing(const QString& text, const QString& parentPath, bool acceptNameOnly)
{
    QVector<RemoteEntry> entries;
    const auto lines = text.split(QRegularExpression("[\r\n]+"), Qt::SkipEmptyParts);
    const QRegularExpression unixList(R"(^([dl-])\S*\s+\d+\s+\S+\s+\S+\s+(\d+)\s+\S+\s+\S+\s+\S+\s+(.+)$)");
    const QRegularExpression windowsList(R"(^\d{2}-\d{2}-\d{2}\s+\d{2}:\d{2}[AP]M\s+(<DIR>|\d+)\s+(.+)$)");

    for (const auto& rawLine : lines) {
        const auto line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith("total ")) {
            continue;
        }

        RemoteEntry entry;
        entry.raw = line;

        auto unixMatch = unixList.match(line);
        if (unixMatch.hasMatch()) {
            entry.directory = unixMatch.captured(1) == "d";
            entry.size = unixMatch.captured(2).toLongLong();
            entry.name = unixMatch.captured(3).trimmed();
        } else {
            auto windowsMatch = windowsList.match(line);
            if (windowsMatch.hasMatch()) {
                entry.directory = windowsMatch.captured(1) == "<DIR>";
                entry.size = entry.directory ? -1 : windowsMatch.captured(1).toLongLong();
                entry.name = windowsMatch.captured(2).trimmed();
            } else {
                if (!acceptNameOnly) {
                    continue;
                }
                entry.name = line;
            }
        }

        if (entry.name == "." || entry.name == ".." || entry.name.isEmpty()) {
            continue;
        }
        entry.path = RemoteFileClient::joinRemotePath(parentPath, entry.name);
        entries.push_back(entry);
    }

    std::sort(entries.begin(), entries.end(), [](const RemoteEntry& left, const RemoteEntry& right) {
        if (left.directory != right.directory) {
            return left.directory && !right.directory;
        }
        return QString::localeAwareCompare(left.name, right.name) < 0;
    });
    return entries;
}

}

RemoteFileClient::RemoteFileClient(QObject* parent)
    : QObject(parent)
{
    std::call_once(curlInitFlag, [] {
        curl_global_init(CURL_GLOBAL_DEFAULT);
    });
}

RemoteFileClient::~RemoteFileClient() = default;

QVector<RemoteEntry> RemoteFileClient::listDirectory(const ConnectionProfile& profile, const QString& remotePath, QString* error)
{
    if (profile.protocol.toLower() == "sftp") {
        return listDirectoryWithSsh(profile, remotePath, error);
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        if (error) {
            *error = "无法初始化 curl。";
        }
        return {};
    }

    QByteArray response;
    char errorBuffer[CURL_ERROR_SIZE] = {};
    const auto normalizedPath = normalizeRemotePath(remotePath);
    const auto url = buildUrl(profile, normalizedPath).toUtf8();
    const auto password = ConnectionStore::unprotectPassword(profile.encryptedPassword).toUtf8();

    applyCommonOptions(curl, profile, url, password, errorBuffer);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeToByteArray);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

    const CURLcode code = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    if (code != CURLE_OK) {
        if (error) {
            *error = errorBuffer[0] ? QString::fromUtf8(errorBuffer) : QString::fromUtf8(curl_easy_strerror(code));
        }
        return {};
    }

    return parseListing(QString::fromUtf8(response), normalizedPath, true);
}

bool RemoteFileClient::downloadFile(const ConnectionProfile& profile, const QString& remotePath, const QString& localPath, QString* error)
{
    if (profile.protocol.toLower() == "sftp") {
        return downloadFileWithWinScp(profile, remotePath, localPath, error);
    }

    QFile file(localPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        if (error) {
            *error = "无法初始化 curl。";
        }
        return false;
    }

    char errorBuffer[CURL_ERROR_SIZE] = {};
    const auto url = buildUrl(profile, normalizeRemotePath(remotePath)).toUtf8();
    const auto password = ConnectionStore::unprotectPassword(profile.encryptedPassword).toUtf8();

    applyCommonOptions(curl, profile, url, password, errorBuffer);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeToFile);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &file);

    const CURLcode code = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    file.close();

    if (code != CURLE_OK) {
        if (error) {
            *error = errorBuffer[0] ? QString::fromUtf8(errorBuffer) : QString::fromUtf8(curl_easy_strerror(code));
        }
        QFile::remove(localPath);
        return false;
    }
    return true;
}

bool RemoteFileClient::uploadFile(const ConnectionProfile& profile, const QString& localPath, const QString& remotePath, QString* error)
{
    if (profile.protocol.toLower() == "sftp") {
        return uploadFileWithWinScp(profile, localPath, remotePath, error);
    }

    QFile file(localPath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        if (error) {
            *error = "无法初始化 curl。";
        }
        return false;
    }

    char errorBuffer[CURL_ERROR_SIZE] = {};
    const auto url = buildUrl(profile, normalizeRemotePath(remotePath)).toUtf8();
    const auto password = ConnectionStore::unprotectPassword(profile.encryptedPassword).toUtf8();

    applyCommonOptions(curl, profile, url, password, errorBuffer);
    curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
    curl_easy_setopt(curl, CURLOPT_READFUNCTION, readFromFile);
    curl_easy_setopt(curl, CURLOPT_READDATA, &file);
    curl_easy_setopt(curl, CURLOPT_INFILESIZE_LARGE, static_cast<curl_off_t>(file.size()));
    curl_easy_setopt(curl, CURLOPT_FTP_CREATE_MISSING_DIRS, CURLFTP_CREATE_DIR_RETRY);

    const CURLcode code = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    if (code != CURLE_OK) {
        if (error) {
            *error = errorBuffer[0] ? QString::fromUtf8(errorBuffer) : QString::fromUtf8(curl_easy_strerror(code));
        }
        return false;
    }
    return true;
}

QString RemoteFileClient::joinRemotePath(const QString& directory, const QString& name)
{
    auto dir = normalizeRemotePath(directory);
    auto cleanName = name;
    cleanName.replace('\\', '/');
    while (cleanName.startsWith('/')) {
        cleanName.remove(0, 1);
    }
    if (dir.endsWith('/')) {
        return dir + cleanName;
    }
    return dir + "/" + cleanName;
}

QVector<RemoteEntry> RemoteFileClient::listDirectoryWithWinScp(const ConnectionProfile& profile, const QString& remotePath, QString* error)
{
    QString output;
    const auto normalizedPath = normalizeRemotePath(remotePath);
    const QStringList commands = {
        "option batch abort",
        "option confirm off",
        "open " + winScpSessionUrl(profile) + " -hostkey=*",
        "ls " + quoteWinScpArg(normalizedPath),
        "exit"
    };
    if (!runWinScp(profile, commands, &output, error)) {
        return {};
    }
    return parseListing(output, normalizedPath, false);
}

QVector<RemoteEntry> RemoteFileClient::listDirectoryWithSsh(const ConnectionProfile& profile, const QString& remotePath, QString* error)
{
    const auto exe = plinkExecutable();
    if (exe.isEmpty()) {
        if (error) {
            *error = "未找到 plink.exe，无法列出远程目录。";
        }
        return {};
    }

    const auto hostKey = probeSshHostKey(profile);
    if (hostKey.isEmpty()) {
        if (error) {
            *error = "无法确认 SSH 主机指纹，无法列出远程目录。";
        }
        return {};
    }

    const auto password = ConnectionStore::unprotectPassword(profile.encryptedPassword);
    const auto port = profile.port > 0 ? profile.port : 22;
    const auto normalizedPath = normalizeRemotePath(remotePath);
    const auto command = QString(
        "python3 -c %1 %2")
        .arg(
            sshQuote(
                "import json, os, sys; "
                "base=sys.argv[1]; "
                "emit=lambda name: print(json.dumps(dict(name=name, dir=os.path.isdir(os.path.join(base,name)), size=os.lstat(os.path.join(base,name)).st_size), ensure_ascii=False)); "
                "[emit(name) for name in sorted(os.listdir(base), key=lambda x: x.lower())]"))
        .arg(sshQuote(normalizedPath));

    QStringList args = {
        "-ssh",
        "-batch",
        "-hostkey", hostKey,
        "-P", QString::number(port),
        "-l", profile.username
    };
    if (!password.isEmpty()) {
        args << "-pw" << password;
    }
    args << profile.host << command;

    QProcess process;
    process.setProgram(exe);
    process.setArguments(args);
    process.start();
    if (!process.waitForStarted(10000)) {
        if (error) {
            *error = process.errorString();
        }
        return {};
    }
    if (!process.waitForFinished(30000)) {
        process.kill();
        process.waitForFinished(1000);
        if (error) {
            *error = "列出远程目录超时。";
        }
        return {};
    }

    const auto stdoutText = decodeProcessOutput(process.readAllStandardOutput());
    auto stderrText = decodeProcessOutput(process.readAllStandardError());
    if (!password.isEmpty()) {
        stderrText.replace(password, "******");
    }

    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (error) {
            *error = stderrText.trimmed().isEmpty()
                ? QString("列出远程目录失败，退出码：%1。").arg(process.exitCode())
                : stderrText.trimmed();
        }
        return {};
    }

    QVector<RemoteEntry> entries;
    for (const auto& rawLine : stdoutText.split(QRegularExpression("[\r\n]+"), Qt::SkipEmptyParts)) {
        const auto doc = QJsonDocument::fromJson(rawLine.toUtf8());
        if (!doc.isObject()) {
            continue;
        }

        const auto obj = doc.object();
        RemoteEntry entry;
        entry.directory = obj.value("dir").toBool();
        entry.size = obj.value("size").toVariant().toLongLong();
        entry.name = obj.value("name").toString();
        if (entry.name == "." || entry.name == ".." || entry.name.isEmpty()) {
            continue;
        }
        entry.path = joinRemotePath(normalizedPath, entry.name);
        entry.raw = rawLine;
        entries.push_back(entry);
    }

    std::sort(entries.begin(), entries.end(), [](const RemoteEntry& left, const RemoteEntry& right) {
        if (left.directory != right.directory) {
            return left.directory && !right.directory;
        }
        return QString::localeAwareCompare(left.name, right.name) < 0;
    });
    return entries;
}

bool RemoteFileClient::downloadFileWithWinScp(const ConnectionProfile& profile, const QString& remotePath, const QString& localPath, QString* error)
{
    QString output;
    const QStringList commands = {
        "option batch abort",
        "option confirm off",
        "open " + winScpSessionUrl(profile) + " -hostkey=*",
        "get " + quoteWinScpArg(normalizeRemotePath(remotePath)) + " " + quoteWinScpArg(QDir::toNativeSeparators(localPath)),
        "exit"
    };
    return runWinScp(profile, commands, &output, error);
}

bool RemoteFileClient::uploadFileWithWinScp(const ConnectionProfile& profile, const QString& localPath, const QString& remotePath, QString* error)
{
    QString output;
    const QStringList commands = {
        "option batch abort",
        "option confirm off",
        "open " + winScpSessionUrl(profile) + " -hostkey=*",
        "put " + quoteWinScpArg(QDir::toNativeSeparators(localPath)) + " " + quoteWinScpArg(normalizeRemotePath(remotePath)),
        "exit"
    };
    return runWinScp(profile, commands, &output, error);
}

bool RemoteFileClient::runWinScp(const ConnectionProfile& profile, const QStringList& commands, QString* output, QString* error) const
{
    const auto exe = winScpExecutable();
    if (exe.isEmpty()) {
        if (error) {
            *error = "未找到 WinSCP.com，预期路径为 C:/opt/WinSCP/WinSCP.com。";
        }
        return false;
    }

    auto execute = [&](const QStringList& runCommands, QString* runOutput, QString* runError, QString* detectedHostKey) {
        QProcess process;
        QStringList arguments;
        arguments << "/ini=nul" << "/nointeractiveinput" << "/command";
        arguments << runCommands;
        process.setProgram(exe);
        process.setArguments(arguments);
        process.start();

        if (!process.waitForStarted(10000)) {
            if (runError) {
                *runError = process.errorString();
            }
            return false;
        }
        process.waitForFinished(-1);

        const auto stdoutText = decodeProcessOutput(process.readAllStandardOutput());
        const auto stderrText = decodeProcessOutput(process.readAllStandardError());
        const auto rawText = (stderrText + "\n" + stdoutText).trimmed();
        if (runOutput) {
            *runOutput = stdoutText + "\n" + stderrText;
        }
        if (detectedHostKey) {
            *detectedHostKey = extractWinScpHostKey(rawText);
        }

        if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
            const auto cleanedText = cleanWinScpOutput(rawText, runCommands, profile);
            if (runError) {
                *runError = cleanedText.isEmpty()
                    ? QString("WinSCP 执行失败，退出码：%1。").arg(process.exitCode())
                    : cleanedText;
            }
            return false;
        }
        return true;
    };

    QString firstOutput;
    QString firstError;
    QString detectedHostKey;
    if (execute(commands, &firstOutput, &firstError, &detectedHostKey)) {
        if (output) {
            *output = firstOutput;
        }
        return true;
    }

    if (!detectedHostKey.isEmpty()) {
        const auto retriedCommands = applyWinScpHostKey(commands, detectedHostKey);
        QString secondOutput;
        QString secondError;
        QString ignoredHostKey;
        if (execute(retriedCommands, &secondOutput, &secondError, &ignoredHostKey)) {
            if (output) {
                *output = secondOutput;
            }
            return true;
        }
        firstError = secondError;
    }

    if (error) {
        *error = firstError;
    }
    if (output) {
        *output = firstOutput;
    }
    return false;
}

QString RemoteFileClient::winScpExecutable() const
{
    const QStringList candidates = {
        "C:/opt/WinSCP/WinSCP.com",
        "C:/opt/.deps/winscp_6_x64/WinSCP.com"
    };
    for (const auto& candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    return {};
}

QString RemoteFileClient::winScpSessionUrl(const ConnectionProfile& profile) const
{
    QUrl url;
    url.setScheme("sftp");
    url.setHost(profile.host);
    url.setPort(profile.port > 0 ? profile.port : 22);
    url.setUserName(profile.username);
    url.setPassword(ConnectionStore::unprotectPassword(profile.encryptedPassword));
    return QString::fromUtf8(url.toEncoded());
}

QString RemoteFileClient::quoteWinScpArg(const QString& value) const
{
    auto escaped = value;
    escaped.replace('"', "\"\"");
    return "\"" + escaped + "\"";
}

QString RemoteFileClient::decodeProcessOutput(const QByteArray& bytes) const
{
    if (bytes.isEmpty()) {
        return {};
    }

    QStringDecoder utf8(QStringConverter::Utf8);
    const QString utf8Text = utf8(bytes);
    if (!utf8.hasError()) {
        return utf8Text;
    }

    QStringDecoder gb18030("GB18030");
    const QString gbText = gb18030(bytes);
    if (!gb18030.hasError()) {
        return gbText;
    }

    return QString::fromLocal8Bit(bytes);
}

QString RemoteFileClient::cleanWinScpOutput(const QString& text, const QStringList& commands, const ConnectionProfile& profile) const
{
    QString scrubbed = text;
    const auto password = ConnectionStore::unprotectPassword(profile.encryptedPassword);
    if (!password.isEmpty()) {
        scrubbed.replace(password, "******");
    }

    QStringList commandPrefixes = {"batch ", "confirm ", "option ", "open ", "ls ", "get ", "put ", "exit"};
    for (const auto& command : commands) {
        const auto trimmed = command.trimmed();
        if (!trimmed.isEmpty()) {
            commandPrefixes.push_back(trimmed);
            commandPrefixes.push_back("> " + trimmed);
        }
    }

    QStringList lines;
    for (const auto& rawLine : scrubbed.split(QRegularExpression("[\r\n]+"), Qt::SkipEmptyParts)) {
        auto line = rawLine.trimmed();
        if (line.isEmpty()) {
            continue;
        }

        bool isCommandEcho = false;
        for (const auto& prefix : commandPrefixes) {
            if (line == prefix || line.startsWith(prefix)) {
                isCommandEcho = true;
                break;
            }
        }
        if (isCommandEcho) {
            continue;
        }

        if (line.startsWith("Searching for host") || line.startsWith("Connecting to ")) {
            continue;
        }

        lines.push_back(line);
        if (lines.size() >= 10) {
            break;
        }
    }

    return lines.join('\n');
}

QString RemoteFileClient::extractWinScpHostKey(const QString& text) const
{
    const QList<QRegularExpression> patterns = {
        QRegularExpression(QString::fromUtf8("主机密钥指纹为([^。\\r\\n]+)")),
        QRegularExpression(R"(Host key fingerprint is:\s*([^\r\n]+))")
    };

    for (const auto& pattern : patterns) {
        const auto match = pattern.match(text);
        if (match.hasMatch()) {
            return match.captured(1).trimmed();
        }
    }
    return {};
}

QStringList RemoteFileClient::applyWinScpHostKey(const QStringList& commands, const QString& hostKey) const
{
    QStringList updated;
    const auto escapedHostKey = hostKey;
    for (auto command : commands) {
        if (command.startsWith("open ", Qt::CaseInsensitive)) {
            command.replace("-hostkey=*", "-hostkey=\"\"" + escapedHostKey + "\"\"");
        }
        updated.push_back(command);
    }
    return updated;
}

QString RemoteFileClient::plinkExecutable() const
{
    const QStringList candidates = {
        "C:/opt/.deps/plink_0.83_x64/plink.exe",
        "C:/opt/.deps/plink_latest_x64/plink.exe",
        "C:/opt/PuTTY/plink.exe"
    };
    for (const auto& candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    return QStandardPaths::findExecutable("plink.exe");
}

QString RemoteFileClient::probeSshHostKey(const ConnectionProfile& profile) const
{
    const auto exe = plinkExecutable();
    if (exe.isEmpty()) {
        return {};
    }

    const auto password = ConnectionStore::unprotectPassword(profile.encryptedPassword);
    const auto port = profile.port > 0 ? profile.port : 22;
    QStringList args = {
        "-ssh",
        "-batch",
        "-v",
        "-P", QString::number(port),
        "-l", profile.username
    };
    if (!password.isEmpty()) {
        args << "-pw" << password;
    }
    args << profile.host << "exit";

    QProcess process;
    process.setProgram(exe);
    process.setArguments(args);
    process.start();
    if (!process.waitForStarted(8000)) {
        return {};
    }
    if (!process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }

    QString text = decodeProcessOutput(process.readAllStandardError()) + "\n" + decodeProcessOutput(process.readAllStandardOutput());
    if (!password.isEmpty()) {
        text.replace(password, "******");
    }
    const auto match = QRegularExpression(R"(SHA256:[A-Za-z0-9+/=]+)").match(text);
    return match.hasMatch() ? match.captured(0) : QString();
}

QString RemoteFileClient::sshQuote(const QString& value) const
{
    auto escaped = value;
    escaped.replace('\'', "'\"'\"'");
    return "'" + escaped + "'";
}

QString RemoteFileClient::buildUrl(const ConnectionProfile& profile, const QString& remotePath) const
{
    const auto protocol = profile.protocol.toLower() == "ftp" ? "ftp" : "sftp";
    const auto port = profile.port > 0 ? profile.port : (protocol == "ftp" ? 21 : 22);

    QUrl url;
    url.setScheme(protocol);
    url.setHost(profile.host);
    url.setPort(port);
    url.setPath(normalizeRemotePath(remotePath));
    return QString::fromUtf8(url.toEncoded());
}

void RemoteFileClient::applyCommonOptions(void* curlHandle, const ConnectionProfile& profile, const QByteArray& url, const QByteArray& password, char* errorBuffer) const
{
    auto* curl = static_cast<CURL*>(curlHandle);
    const auto username = profile.username.toUtf8();

    curl_easy_setopt(curl, CURLOPT_URL, url.constData());
    curl_easy_setopt(curl, CURLOPT_USERNAME, username.constData());
    curl_easy_setopt(curl, CURLOPT_PASSWORD, password.constData());
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errorBuffer);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 0L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USE_SSL, CURLUSESSL_TRY);
    curl_easy_setopt(curl, CURLOPT_SSH_AUTH_TYPES, CURLSSH_AUTH_ANY);
}
