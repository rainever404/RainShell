#pragma once

#include "ConnectionStore.h"
#include "RemoteFileClient.h"

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QTabWidget>
#include <QTreeWidget>

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void newTerminal();
    void saveConnection();
    void deleteConnection();
    void loadSelectedConnection(int row);
    void connectRemote();
    void refreshRemote();
    void openRemoteItem(QTreeWidgetItem* item, int column);
    void uploadFile();
    void downloadSelectedFile();
    void editSelectedFile();
    void saveCurrentEditor();

private:
    QWidget* createActivityBar();
    QWidget* createSidePanel();
    QWidget* createConnectionForm();
    QWidget* createRemoteActions();

    void reloadConnectionList();
    ConnectionProfile currentProfileFromForm() const;
    void populateRemoteTree(const QString& remotePath, QTreeWidgetItem* parentItem);
    QTreeWidgetItem* selectedRemoteItem() const;
    QString selectedRemotePath() const;
    bool selectedRemoteIsDirectory() const;
    void setStatus(const QString& message);
    QPlainTextEdit* currentEditor() const;
    void openEditorForRemoteFile(const ConnectionProfile& profile, const QString& remotePath, const QString& localPath);
    void openRemoteTerminal(const ConnectionProfile& profile);

    ConnectionStore* store_ = nullptr;
    RemoteFileClient* remoteClient_ = nullptr;

    QListWidget* connectionList_ = nullptr;
    QComboBox* protocolBox_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QLineEdit* hostEdit_ = nullptr;
    QLineEdit* portEdit_ = nullptr;
    QLineEdit* userEdit_ = nullptr;
    QLineEdit* passwordEdit_ = nullptr;
    QLineEdit* rootEdit_ = nullptr;
    QTreeWidget* remoteTree_ = nullptr;
    QTabWidget* editorTabs_ = nullptr;
    QTabWidget* terminalTabs_ = nullptr;
    QLabel* statusLabel_ = nullptr;
};
