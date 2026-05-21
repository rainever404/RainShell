#pragma once

#include "ConnectionStore.h"

#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QWidget>

class QEvent;

class TerminalWidget final : public QWidget {
    Q_OBJECT

public:
    explicit TerminalWidget(QWidget* parent = nullptr);
    explicit TerminalWidget(const ConnectionProfile& profile, QWidget* parent = nullptr);
    ~TerminalWidget() override;
    QString title() const;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

public slots:
    void startShell();

private slots:
    void submitCommand();
    void readStdout();
    void readStderr();
    void processError(QProcess::ProcessError error);
    void processFinished(int exitCode, QProcess::ExitStatus status);

private:
    enum class SessionKind {
        LocalPowerShell,
        RemoteSsh
    };

    TerminalWidget(SessionKind kind, const ConnectionProfile& profile, QWidget* parent);

    void appendText(const QString& text);
    QString decodeOutput(const QByteArray& bytes) const;
    QString sanitizeOutput(const QString& text) const;
    void updateInputFocusIndicator(bool active);
    QString plinkExecutable() const;
    QString probeRemoteHostKey(const QString& plinkPath);
    QString scrubSecret(QString text) const;

    QPlainTextEdit* output_ = nullptr;
    QWidget* inputBar_ = nullptr;
    QLabel* promptLabel_ = nullptr;
    QLineEdit* input_ = nullptr;
    QLabel* inputStateLabel_ = nullptr;
    QProcess* process_ = nullptr;
    SessionKind sessionKind_ = SessionKind::LocalPowerShell;
    ConnectionProfile remoteProfile_;
    int sessionNumber_ = 0;
    static int nextSessionNumber_;
};
