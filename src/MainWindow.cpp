#include "MainWindow.h"

#include "TerminalWidget.h"
#include "Theme.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryFile>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QString sanitizeFileName(QString value)
{
    value.replace('\\', '_');
    value.replace('/', '_');
    value.replace(':', '_');
    value.replace('*', '_');
    value.replace('?', '_');
    value.replace('"', '_');
    value.replace('<', '_');
    value.replace('>', '_');
    value.replace('|', '_');
    return value;
}

QToolButton* makeActivityButton(const QString& text)
{
    auto* button = new QToolButton;
    button->setText(text);
    button->setAutoRaise(true);
    button->setFixedSize(42, 38);
    return button;
}

}

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , store_(new ConnectionStore(this))
    , remoteClient_(new RemoteFileClient(this))
{
    setWindowTitle("雨壳终端");
    qApp->setPalette(RainShell::lightPalette());
    qApp->setStyleSheet(RainShell::lightStyleSheet());

    auto* toolbar = addToolBar("工作区");
    toolbar->setMovable(false);
    toolbar->addAction("新建终端", this, &MainWindow::newTerminal);
    toolbar->addAction("保存编辑器", this, &MainWindow::saveCurrentEditor);

    auto* root = new QWidget(this);
    auto* rootLayout = new QHBoxLayout(root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->addWidget(createActivityBar());

    auto* workspace = new QSplitter(Qt::Horizontal, root);
    workspace->addWidget(createSidePanel());

    auto* center = new QSplitter(Qt::Vertical, workspace);
    editorTabs_ = new QTabWidget(center);
    editorTabs_->setTabsClosable(true);
    connect(editorTabs_, &QTabWidget::tabCloseRequested, this, [this](int index) {
        auto* widget = editorTabs_->widget(index);
        editorTabs_->removeTab(index);
        if (widget) {
            widget->deleteLater();
        }
    });

    terminalTabs_ = new QTabWidget(center);
    terminalTabs_->setTabsClosable(true);
    connect(terminalTabs_, &QTabWidget::tabCloseRequested, this, [this](int index) {
        auto* widget = terminalTabs_->widget(index);
        terminalTabs_->removeTab(index);
        if (widget) {
            widget->deleteLater();
        }
    });

    center->addWidget(editorTabs_);
    center->addWidget(terminalTabs_);
    center->setStretchFactor(0, 3);
    center->setStretchFactor(1, 2);

    workspace->addWidget(center);
    workspace->setStretchFactor(0, 0);
    workspace->setStretchFactor(1, 1);
    workspace->setSizes({340, 940});
    rootLayout->addWidget(workspace, 1);
    setCentralWidget(root);

    statusLabel_ = new QLabel("就绪", this);
    statusBar()->addWidget(statusLabel_, 1);

    QString error;
    if (!store_->load(&error)) {
        QMessageBox::warning(this, "连接存储", error);
    }
    reloadConnectionList();
    newTerminal();
}

QWidget* MainWindow::createActivityBar()
{
    auto* panel = new QWidget(this);
    panel->setObjectName("ActivityBar");
    panel->setFixedWidth(48);
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(3, 8, 3, 8);
    layout->setSpacing(6);
    layout->addWidget(makeActivityButton("资源"));
    layout->addWidget(makeActivityButton("远程"));
    layout->addWidget(makeActivityButton("终端"));
    layout->addStretch(1);
    return panel;
}

QWidget* MainWindow::createSidePanel()
{
    auto* panel = new QWidget(this);
    panel->setObjectName("SidePanel");
    panel->setMinimumWidth(300);

    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);

    auto* title = new QLabel("雨壳终端", panel);
    title->setObjectName("SideTitle");
    layout->addWidget(title);

    connectionList_ = new QListWidget(panel);
    connectionList_->setMinimumHeight(110);
    connect(connectionList_, &QListWidget::currentRowChanged, this, &MainWindow::loadSelectedConnection);
    layout->addWidget(connectionList_);
    layout->addWidget(createConnectionForm());
    layout->addWidget(createRemoteActions());

    remoteTree_ = new QTreeWidget(panel);
    remoteTree_->setHeaderLabels({"名称", "类型", "大小"});
    remoteTree_->setRootIsDecorated(true);
    remoteTree_->setUniformRowHeights(true);
    connect(remoteTree_, &QTreeWidget::itemDoubleClicked, this, &MainWindow::openRemoteItem);
    layout->addWidget(remoteTree_, 1);

    return panel;
}

QWidget* MainWindow::createConnectionForm()
{
    auto* container = new QWidget(this);
    auto* form = new QFormLayout(container);
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(6);

    nameEdit_ = new QLineEdit(container);
    protocolBox_ = new QComboBox(container);
    protocolBox_->addItems({"sftp", "ftp"});
    hostEdit_ = new QLineEdit(container);
    portEdit_ = new QLineEdit(container);
    userEdit_ = new QLineEdit(container);
    passwordEdit_ = new QLineEdit(container);
    passwordEdit_->setEchoMode(QLineEdit::Password);
    rootEdit_ = new QLineEdit(container);
    rootEdit_->setText("/");

    form->addRow("名称", nameEdit_);
    form->addRow("协议", protocolBox_);
    form->addRow("主机", hostEdit_);
    form->addRow("端口", portEdit_);
    form->addRow("用户", userEdit_);
    form->addRow("密码", passwordEdit_);
    form->addRow("根目录", rootEdit_);

    auto* buttons = new QWidget(container);
    auto* row = new QHBoxLayout(buttons);
    row->setContentsMargins(0, 0, 0, 0);
    auto* save = new QPushButton("保存", buttons);
    auto* remove = new QPushButton("删除", buttons);
    auto* connectButton = new QPushButton("连接", buttons);
    row->addWidget(save);
    row->addWidget(remove);
    row->addWidget(connectButton);
    connect(save, &QPushButton::clicked, this, &MainWindow::saveConnection);
    connect(remove, &QPushButton::clicked, this, &MainWindow::deleteConnection);
    connect(connectButton, &QPushButton::clicked, this, &MainWindow::connectRemote);
    form->addRow(buttons);

    return container;
}

QWidget* MainWindow::createRemoteActions()
{
    auto* container = new QWidget(this);
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    auto* refresh = new QPushButton("刷新", container);
    auto* upload = new QPushButton("上传", container);
    auto* download = new QPushButton("下载", container);
    auto* edit = new QPushButton("编辑", container);
    layout->addWidget(refresh);
    layout->addWidget(upload);
    layout->addWidget(download);
    layout->addWidget(edit);

    connect(refresh, &QPushButton::clicked, this, &MainWindow::refreshRemote);
    connect(upload, &QPushButton::clicked, this, &MainWindow::uploadFile);
    connect(download, &QPushButton::clicked, this, &MainWindow::downloadSelectedFile);
    connect(edit, &QPushButton::clicked, this, &MainWindow::editSelectedFile);
    return container;
}

void MainWindow::newTerminal()
{
    auto* terminal = new TerminalWidget(this);
    const int index = terminalTabs_->addTab(terminal, terminal->title());
    terminalTabs_->setCurrentIndex(index);
}

void MainWindow::saveConnection()
{
    auto profile = currentProfileFromForm();
    if (profile.host.trimmed().isEmpty()) {
        QMessageBox::warning(this, "连接", "主机不能为空。");
        return;
    }

    const auto* selected = connectionList_->currentItem();
    if (selected) {
        profile.id = selected->data(Qt::UserRole).toString();
    }

    store_->upsert(profile);
    QString error;
    if (!store_->save(&error)) {
        QMessageBox::warning(this, "连接存储", error);
        return;
    }
    reloadConnectionList();
    setStatus("连接已保存。");
}

void MainWindow::deleteConnection()
{
    const auto* selected = connectionList_->currentItem();
    if (!selected) {
        return;
    }
    store_->removeById(selected->data(Qt::UserRole).toString());
    QString error;
    if (!store_->save(&error)) {
        QMessageBox::warning(this, "连接存储", error);
        return;
    }
    reloadConnectionList();
    setStatus("连接已删除。");
}

void MainWindow::loadSelectedConnection(int row)
{
    if (row < 0) {
        return;
    }
    const auto* item = connectionList_->item(row);
    if (!item) {
        return;
    }

    const auto profile = store_->findById(item->data(Qt::UserRole).toString());
    nameEdit_->setText(profile.name);
    protocolBox_->setCurrentText(profile.protocol);
    hostEdit_->setText(profile.host);
    portEdit_->setText(QString::number(profile.port));
    userEdit_->setText(profile.username);
    passwordEdit_->setText(ConnectionStore::unprotectPassword(profile.encryptedPassword));
    rootEdit_->setText(profile.remoteRoot.isEmpty() ? "/" : profile.remoteRoot);
}

void MainWindow::connectRemote()
{
    remoteTree_->clear();
    const auto profile = currentProfileFromForm();
    populateRemoteTree(profile.remoteRoot, nullptr);
    openRemoteTerminal(profile);
}

void MainWindow::refreshRemote()
{
    const auto path = selectedRemotePath().isEmpty() ? currentProfileFromForm().remoteRoot : selectedRemotePath();
    if (selectedRemoteItem() && selectedRemoteIsDirectory()) {
        populateRemoteTree(path, selectedRemoteItem());
    } else {
        populateRemoteTree(currentProfileFromForm().remoteRoot, nullptr);
    }
}

void MainWindow::openRemoteItem(QTreeWidgetItem* item, int)
{
    if (!item) {
        return;
    }
    if (item->data(0, Qt::UserRole + 1).toBool()) {
        populateRemoteTree(item->data(0, Qt::UserRole).toString(), item);
    } else {
        editSelectedFile();
    }
}

void MainWindow::uploadFile()
{
    const auto profile = currentProfileFromForm();
    if (profile.host.trimmed().isEmpty()) {
        QMessageBox::warning(this, "上传", "请先填写并连接远程主机。");
        return;
    }

    const auto localPath = QFileDialog::getOpenFileName(this, "选择上传文件");
    if (localPath.isEmpty()) {
        return;
    }

    QString targetDirectory = profile.remoteRoot;
    if (selectedRemoteItem()) {
        targetDirectory = selectedRemoteIsDirectory()
            ? selectedRemotePath()
            : QFileInfo(selectedRemotePath()).path();
    }
    const auto remotePath = RemoteFileClient::joinRemotePath(targetDirectory, QFileInfo(localPath).fileName());

    setStatus("正在上传 " + QFileInfo(localPath).fileName());
    QString error;
    if (!remoteClient_->uploadFile(profile, localPath, remotePath, &error)) {
        QMessageBox::warning(this, "上传", error);
        return;
    }
    setStatus("已上传 " + remotePath);
    refreshRemote();
}

void MainWindow::downloadSelectedFile()
{
    if (!selectedRemoteItem()) {
        QMessageBox::warning(this, "下载", "请先在远程文件列表中选择一个文件。");
        return;
    }
    if (selectedRemoteIsDirectory()) {
        QMessageBox::warning(this, "下载", "当前选择的是目录，请选择文件。");
        return;
    }

    const auto remotePath = selectedRemotePath();
    const auto localPath = QFileDialog::getSaveFileName(this, "保存下载文件", QFileInfo(remotePath).fileName());
    if (localPath.isEmpty()) {
        return;
    }

    setStatus("正在下载 " + remotePath);
    QString error;
    if (!remoteClient_->downloadFile(currentProfileFromForm(), remotePath, localPath, &error)) {
        QMessageBox::warning(this, "下载", error);
        return;
    }
    setStatus("已下载 " + remotePath);
}

void MainWindow::editSelectedFile()
{
    if (!selectedRemoteItem()) {
        QMessageBox::warning(this, "远程编辑", "请先在远程文件列表中选择一个文件。");
        return;
    }
    if (selectedRemoteIsDirectory()) {
        QMessageBox::warning(this, "远程编辑", "当前选择的是目录，请选择文件。");
        return;
    }

    const auto profile = currentProfileFromForm();
    const auto remotePath = selectedRemotePath();
    const auto cacheBase = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(cacheBase);
    const auto localPath = QDir(cacheBase).filePath("remote_" + sanitizeFileName(profile.host + "_" + remotePath));

    setStatus("正在打开远程文件 " + remotePath);
    QString error;
    if (!remoteClient_->downloadFile(profile, remotePath, localPath, &error)) {
        QMessageBox::warning(this, "远程编辑", error);
        return;
    }
    openEditorForRemoteFile(profile, remotePath, localPath);
}

void MainWindow::saveCurrentEditor()
{
    auto* editor = currentEditor();
    if (!editor) {
        return;
    }

    const auto localPath = editor->property("localPath").toString();
    const auto remotePath = editor->property("remotePath").toString();
    if (localPath.isEmpty() || remotePath.isEmpty()) {
        return;
    }

    QFile file(localPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QMessageBox::warning(this, "保存编辑器", file.errorString());
        return;
    }
    file.write(editor->toPlainText().toUtf8());
    file.close();

    ConnectionProfile profile;
    profile.protocol = editor->property("protocol").toString();
    profile.host = editor->property("host").toString();
    profile.port = editor->property("port").toInt();
    profile.username = editor->property("username").toString();
    profile.encryptedPassword = editor->property("password").toString();
    profile.remoteRoot = editor->property("remoteRoot").toString();

    QString error;
    if (!remoteClient_->uploadFile(profile, localPath, remotePath, &error)) {
        QMessageBox::warning(this, "保存远程文件", error);
        return;
    }
    setStatus("已保存 " + remotePath);
}

void MainWindow::reloadConnectionList()
{
    connectionList_->clear();
    for (const auto& profile : store_->profiles()) {
        auto* item = new QListWidgetItem(profile.displayName(), connectionList_);
        item->setData(Qt::UserRole, profile.id);
        connectionList_->addItem(item);
    }
}

ConnectionProfile MainWindow::currentProfileFromForm() const
{
    ConnectionProfile profile;
    profile.name = nameEdit_->text().trimmed();
    profile.protocol = protocolBox_->currentText().trimmed().toLower();
    profile.host = hostEdit_->text().trimmed();
    profile.port = portEdit_->text().trimmed().isEmpty()
        ? (profile.protocol == "ftp" ? 21 : 22)
        : portEdit_->text().trimmed().toInt();
    profile.username = userEdit_->text().trimmed();
    profile.encryptedPassword = ConnectionStore::protectPassword(passwordEdit_->text());
    profile.remoteRoot = rootEdit_->text().trimmed().isEmpty() ? "/" : rootEdit_->text().trimmed();
    return profile;
}

void MainWindow::populateRemoteTree(const QString& remotePath, QTreeWidgetItem* parentItem)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    const auto entries = remoteClient_->listDirectory(currentProfileFromForm(), remotePath, &error);
    QApplication::restoreOverrideCursor();

    if (!error.isEmpty()) {
        QMessageBox::warning(this, "远程浏览", error);
        return;
    }

    if (parentItem) {
        parentItem->takeChildren();
    } else {
        remoteTree_->clear();
        auto* root = new QTreeWidgetItem(remoteTree_, {remotePath, "目录", ""});
        root->setData(0, Qt::UserRole, remotePath);
        root->setData(0, Qt::UserRole + 1, true);
        parentItem = root;
    }

    for (const auto& entry : entries) {
        auto* child = new QTreeWidgetItem(parentItem, {
            entry.name,
            entry.directory ? "目录" : "文件",
            entry.size >= 0 ? QString::number(entry.size) : ""
        });
        child->setData(0, Qt::UserRole, entry.path);
        child->setData(0, Qt::UserRole + 1, entry.directory);
        if (entry.directory) {
            child->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        }
    }
    parentItem->setExpanded(true);
    remoteTree_->setCurrentItem(parentItem);
    remoteTree_->resizeColumnToContents(0);
    setStatus(QString("已列出 %1，共 %2 项").arg(remotePath).arg(entries.size()));
}

QTreeWidgetItem* MainWindow::selectedRemoteItem() const
{
    return remoteTree_->currentItem();
}

QString MainWindow::selectedRemotePath() const
{
    const auto* item = selectedRemoteItem();
    return item ? item->data(0, Qt::UserRole).toString() : QString();
}

bool MainWindow::selectedRemoteIsDirectory() const
{
    const auto* item = selectedRemoteItem();
    return item && item->data(0, Qt::UserRole + 1).toBool();
}

void MainWindow::setStatus(const QString& message)
{
    statusLabel_->setText(message);
}

QPlainTextEdit* MainWindow::currentEditor() const
{
    return qobject_cast<QPlainTextEdit*>(editorTabs_->currentWidget());
}

void MainWindow::openEditorForRemoteFile(const ConnectionProfile& profile, const QString& remotePath, const QString& localPath)
{
    QFile file(localPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "远程编辑", file.errorString());
        return;
    }

    auto* editor = new QPlainTextEdit(this);
    editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    editor->setPlainText(QString::fromUtf8(file.readAll()));
    editor->setProperty("localPath", localPath);
    editor->setProperty("remotePath", remotePath);
    editor->setProperty("protocol", profile.protocol);
    editor->setProperty("host", profile.host);
    editor->setProperty("port", profile.port);
    editor->setProperty("username", profile.username);
    editor->setProperty("password", profile.encryptedPassword);
    editor->setProperty("remoteRoot", profile.remoteRoot);

    const int index = editorTabs_->addTab(editor, QFileInfo(remotePath).fileName());
    editorTabs_->setCurrentIndex(index);
    setStatus("正在编辑 " + remotePath);
}

void MainWindow::openRemoteTerminal(const ConnectionProfile& profile)
{
    if (profile.host.trimmed().isEmpty()) {
        return;
    }

    auto* terminal = new TerminalWidget(profile, this);
    const int index = terminalTabs_->addTab(terminal, terminal->title());
    terminalTabs_->setCurrentIndex(index);
    setStatus("已打开 SSH 终端：" + profile.displayName());
}
