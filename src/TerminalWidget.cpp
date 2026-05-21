#include "TerminalWidget.h"

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStyle>
#include <QStringConverter>
#include <QTextCursor>
#include <QTimer>
#include <QVBoxLayout>

int TerminalWidget::nextSessionNumber_ = 1;

TerminalWidget::TerminalWidget(QWidget* parent)
    : TerminalWidget(SessionKind::LocalPowerShell, {}, parent)
{
}

TerminalWidget::TerminalWidget(const ConnectionProfile& profile, QWidget* parent)
    : TerminalWidget(SessionKind::RemoteSsh, profile, parent)
{
}

TerminalWidget::TerminalWidget(SessionKind kind, const ConnectionProfile& profile, QWidget* parent)
    : QWidget(parent)
    , process_(new QProcess(this))
    , sessionKind_(kind)
    , remoteProfile_(profile)
    , sessionNumber_(nextSessionNumber_++)
{
    output_ = new QPlainTextEdit(this);
    output_->setObjectName("TerminalOutput");
    output_->setReadOnly(true);
    output_->setLineWrapMode(QPlainTextEdit::NoWrap);
    output_->viewport()->installEventFilter(this);

    inputBar_ = new QWidget(this);
    inputBar_->setObjectName("TerminalInputBar");
    inputBar_->setProperty("active", false);
    auto* inputLayout = new QHBoxLayout(inputBar_);
    inputLayout->setContentsMargins(10, 5, 8, 5);
    inputLayout->setSpacing(8);

    promptLabel_ = new QLabel("PS>", inputBar_);
    promptLabel_->setObjectName("TerminalPrompt");
    promptLabel_->setProperty("active", false);

    input_ = new QLineEdit(this);
    input_->setObjectName("TerminalInput");
    input_->setFrame(false);
    input_->setClearButtonEnabled(true);
    input_->installEventFilter(this);

    inputStateLabel_ = new QLabel("点击输入命令", inputBar_);
    inputStateLabel_->setObjectName("TerminalState");
    inputStateLabel_->setProperty("active", false);

    inputLayout->addWidget(promptLabel_);
    inputLayout->addWidget(input_, 1);
    inputLayout->addWidget(inputStateLabel_);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(output_, 1);
    layout->addWidget(inputBar_);

    connect(input_, &QLineEdit::returnPressed, this, [this] { submitCommand(); });
    connect(process_, &QProcess::readyReadStandardOutput, this, [this] { readStdout(); });
    connect(process_, &QProcess::readyReadStandardError, this, [this] { readStderr(); });
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) { processError(error); });
    connect(process_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this](int exitCode, QProcess::ExitStatus status) {
        processFinished(exitCode, status);
    });

    if (sessionKind_ == SessionKind::RemoteSsh) {
        promptLabel_->setText("SSH>");
        input_->setPlaceholderText("SSH 命令");
    } else {
        promptLabel_->setText("PS>");
        input_->setPlaceholderText("PowerShell 命令");
    }

    startShell();
    QTimer::singleShot(0, this, [this] {
        input_->setFocus(Qt::OtherFocusReason);
        updateInputFocusIndicator(true);
    });
}

TerminalWidget::~TerminalWidget()
{
    if (process_->state() != QProcess::NotRunning) {
        process_->write("exit\r\n");
        if (!process_->waitForFinished(1000)) {
            process_->kill();
            process_->waitForFinished(1000);
        }
    }
}

QString TerminalWidget::title() const
{
    if (sessionKind_ == SessionKind::RemoteSsh) {
        return "SSH " + remoteProfile_.displayName();
    }
    return QString("终端 %1").arg(sessionNumber_);
}

bool TerminalWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == input_) {
        if (event->type() == QEvent::FocusIn) {
            updateInputFocusIndicator(true);
        } else if (event->type() == QEvent::FocusOut) {
            updateInputFocusIndicator(false);
        }
    } else if (watched == output_->viewport() && event->type() == QEvent::MouseButtonPress) {
        input_->setFocus(Qt::MouseFocusReason);
        updateInputFocusIndicator(true);
    }
    return QWidget::eventFilter(watched, event);
}

void TerminalWidget::startShell()
{
    if (process_->state() != QProcess::NotRunning) {
        return;
    }

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("TERM", sessionKind_ == SessionKind::RemoteSsh ? "xterm" : "dumb");
    env.insert("NO_COLOR", "1");
    process_->setProcessEnvironment(env);

    if (sessionKind_ == SessionKind::RemoteSsh) {
        const auto exe = plinkExecutable();
        if (exe.isEmpty()) {
            appendText("未找到 plink.exe，无法打开 SSH 终端。\n");
            return;
        }

        const auto port = remoteProfile_.port > 0 ? remoteProfile_.port : 22;
        const auto password = ConnectionStore::unprotectPassword(remoteProfile_.encryptedPassword);
        const auto hostKey = probeRemoteHostKey(exe);
        if (hostKey.isEmpty()) {
            appendText("无法确认 SSH 主机指纹，已停止连接。请检查主机、端口或网络代理设置。\n");
            return;
        }

        QStringList args = {
            "-ssh",
            "-batch",
            "-hostkey", hostKey,
            "-P", QString::number(port),
            "-l", remoteProfile_.username
        };
        if (!password.isEmpty()) {
            args << "-pw" << password;
        }
        args << remoteProfile_.host;

        process_->setProgram(exe);
        process_->setArguments(args);
        appendText(QString("正在连接 SSH：%1@%2:%3\n").arg(remoteProfile_.username, remoteProfile_.host).arg(port));
        appendText(QString("已确认主机指纹：%1\n").arg(hostKey));
    } else {
        process_->setWorkingDirectory(QDir::homePath());
        process_->setProgram("powershell.exe");
        process_->setArguments({"-NoLogo", "-NoProfile", "-NoExit", "-ExecutionPolicy", "Bypass", "-Command", "chcp 65001 > $null"});
        appendText("RainShell PowerShell 会话已启动。\n");
    }
    process_->start();
}

void TerminalWidget::submitCommand()
{
    const auto command = input_->text();
    if (command.isEmpty()) {
        return;
    }
    input_->clear();
    appendText(QString("\n%1 %2\n").arg(sessionKind_ == SessionKind::RemoteSsh ? "SSH>" : "PS>", command));

    if (process_->state() == QProcess::Running) {
        process_->write(command.toUtf8());
        process_->write("\r\n");
    } else {
        appendText("进程未运行。\n");
    }
}

void TerminalWidget::readStdout()
{
    appendText(decodeOutput(process_->readAllStandardOutput()));
}

void TerminalWidget::readStderr()
{
    appendText(decodeOutput(process_->readAllStandardError()));
}

void TerminalWidget::processError(QProcess::ProcessError error)
{
    appendText(QString("\n进程错误：%1\n").arg(static_cast<int>(error)));
}

void TerminalWidget::processFinished(int exitCode, QProcess::ExitStatus status)
{
    appendText(QString("\n进程已结束：退出码=%1 状态=%2\n").arg(exitCode).arg(static_cast<int>(status)));
}

void TerminalWidget::appendText(const QString& text)
{
    output_->moveCursor(QTextCursor::End);
    output_->insertPlainText(sanitizeOutput(text));
    output_->moveCursor(QTextCursor::End);
}

QString TerminalWidget::decodeOutput(const QByteArray& bytes) const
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

QString TerminalWidget::sanitizeOutput(const QString& text) const
{
    QString result = text;
    result.remove(QRegularExpression("\x1B\\[[0-?]*[ -/]*[@-~]"));
    result.remove(QRegularExpression("\x1B\\][^\x07]*(\x07|\x1B\\\\)"));
    return result;
}

void TerminalWidget::updateInputFocusIndicator(bool active)
{
    inputBar_->setProperty("active", active);
    promptLabel_->setProperty("active", active);
    inputStateLabel_->setProperty("active", active);
    inputStateLabel_->setText(active ? "输入中" : "点击输入命令");

    auto refreshStyle = [](QWidget* widget) {
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
        widget->update();
    };
    refreshStyle(inputBar_);
    refreshStyle(promptLabel_);
    refreshStyle(inputStateLabel_);
}

QString TerminalWidget::plinkExecutable() const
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

QString TerminalWidget::probeRemoteHostKey(const QString& plinkPath)
{
    const auto port = remoteProfile_.port > 0 ? remoteProfile_.port : 22;
    const auto password = ConnectionStore::unprotectPassword(remoteProfile_.encryptedPassword);

    QProcess probe;
    QStringList args = {
        "-ssh",
        "-batch",
        "-v",
        "-P", QString::number(port),
        "-l", remoteProfile_.username
    };
    if (!password.isEmpty()) {
        args << "-pw" << password;
    }
    args << remoteProfile_.host << "exit";

    probe.setProgram(plinkPath);
    probe.setArguments(args);
    probe.start();
    if (!probe.waitForStarted(8000)) {
        appendText("SSH 指纹探测启动失败：" + probe.errorString() + "\n");
        return {};
    }
    if (!probe.waitForFinished(15000)) {
        probe.kill();
        probe.waitForFinished(1000);
        appendText("SSH 指纹探测超时。\n");
        return {};
    }

    const auto text = scrubSecret(decodeOutput(probe.readAllStandardError()) + "\n" + decodeOutput(probe.readAllStandardOutput()));
    const auto match = QRegularExpression(R"(SHA256:[A-Za-z0-9+/=]+)").match(text);
    if (match.hasMatch()) {
        return match.captured(0);
    }

    if (probe.exitCode() == 0) {
        return {};
    }

    appendText("SSH 指纹探测失败：\n" + text + "\n");
    return {};
}

QString TerminalWidget::scrubSecret(QString text) const
{
    const auto password = ConnectionStore::unprotectPassword(remoteProfile_.encryptedPassword);
    if (!password.isEmpty()) {
        text.replace(password, "******");
    }
    return text;
}
