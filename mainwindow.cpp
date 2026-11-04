#include "mainwindow.h"
#include "ftpworker.h"

#include <QAbstractItemView>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTableWidget>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QDateTime>

#include <algorithm>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    buildUi();

    worker_ = new FtpWorker();
    worker_->moveToThread(&workerThread_);
    connect(&workerThread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(this, &MainWindow::requestConnect, worker_, &FtpWorker::connectToServer);
    connect(this, &MainWindow::requestDisconnect, worker_, &FtpWorker::disconnectFromServer);
    connect(this, &MainWindow::requestListDirectory, worker_, &FtpWorker::listDirectory);
    connect(this, &MainWindow::requestDownload, worker_, &FtpWorker::downloadFile);
    connect(this, &MainWindow::requestUpload, worker_, &FtpWorker::uploadFile);
    connect(this, &MainWindow::requestDelete, worker_, &FtpWorker::deleteFile);
    connect(this, &MainWindow::requestCreateDirectory, worker_, &FtpWorker::createDirectory);

    connect(worker_, &FtpWorker::logMessage, this, &MainWindow::onLogMessage);
    connect(worker_, &FtpWorker::connectionStateChanged, this, &MainWindow::onConnectionStateChanged);
    connect(worker_, &FtpWorker::directoryLoaded, this, &MainWindow::onRemoteDirectoryLoaded);
    connect(worker_, &FtpWorker::operationFinished, this, &MainWindow::onOperationFinished);
    connect(worker_, &FtpWorker::errorOccurred, this, &MainWindow::onErrorOccurred);
    workerThread_.setObjectName(QStringLiteral("FtpWorkerThread"));
    workerThread_.start();

    const QString appDataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(appDataDir);
    logFilePath_ = QDir(appDataDir).filePath(QStringLiteral("ftp-client.log"));
    onLogMessage(QStringLiteral("Приложение запущено. Журнал: %1").arg(logFilePath_));
}

MainWindow::~MainWindow()
{
    if (workerThread_.isRunning()) {
        if (worker_)
            QMetaObject::invokeMethod(worker_, "shutdown", Qt::BlockingQueuedConnection);
        workerThread_.quit();
        workerThread_.wait();
    }
}

void MainWindow::buildUi()
{
    setWindowTitle(QStringLiteral("FTP-клиент — курсовой проект"));
    resize(1180, 760);

    auto *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);

    auto *connectionGroup = new QGroupBox(QStringLiteral("Подключение к FTP-серверу"), central);
    auto *connectionLayout = new QHBoxLayout(connectionGroup);
    hostEdit_ = new QLineEdit(QStringLiteral("127.0.0.1"), connectionGroup);
    hostEdit_->setPlaceholderText(QStringLiteral("Адрес сервера"));
    hostEdit_->setMinimumWidth(180);
    portEdit_ = new QLineEdit(QStringLiteral("21"), connectionGroup);
    portEdit_->setMaximumWidth(75);
    usernameEdit_ = new QLineEdit(QStringLiteral("anonymous"), connectionGroup);
    usernameEdit_->setPlaceholderText(QStringLiteral("Логин"));
    passwordEdit_ = new QLineEdit(connectionGroup);
    passwordEdit_->setPlaceholderText(QStringLiteral("Пароль"));
    passwordEdit_->setEchoMode(QLineEdit::Password);
    connectButton_ = new QPushButton(QStringLiteral("Подключиться"), connectionGroup);
    statusLabel_ = new QLabel(QStringLiteral("Не подключено"), connectionGroup);
    connectionLayout->addWidget(new QLabel(QStringLiteral("Сервер:"), connectionGroup));
    connectionLayout->addWidget(hostEdit_, 2);
    connectionLayout->addWidget(new QLabel(QStringLiteral("Порт:"), connectionGroup));
    connectionLayout->addWidget(portEdit_);
    connectionLayout->addWidget(new QLabel(QStringLiteral("Логин:"), connectionGroup));
    connectionLayout->addWidget(usernameEdit_, 1);
    connectionLayout->addWidget(new QLabel(QStringLiteral("Пароль:"), connectionGroup));
    connectionLayout->addWidget(passwordEdit_, 1);
    connectionLayout->addWidget(connectButton_);
    connectionLayout->addWidget(statusLabel_);
    rootLayout->addWidget(connectionGroup);

    auto *splitter = new QSplitter(Qt::Horizontal, central);

    auto *localPanel = new QWidget(splitter);
    auto *localLayout = new QVBoxLayout(localPanel);
    auto *localHeader = new QHBoxLayout();
    localHeader->addWidget(new QLabel(QStringLiteral("Локальная файловая система"), localPanel));
    localHeader->addStretch();
    auto *localUpButton = new QPushButton(QStringLiteral("↑ Вверх"), localPanel);
    driveBox_ = new QComboBox(this);
    for (const QFileInfo &drive : QDir::drives()) {
        driveBox_->addItem(QDir::toNativeSeparators(drive.absolutePath()),
                           drive.absolutePath());
        connect(driveBox_, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
            setLocalPath(driveBox_->itemData(index).toString());
        });
    }

    localHeader->addWidget(driveBox_);
    localHeader->addWidget(localUpButton);
    localLayout->addLayout(localHeader);
    localPathLabel_ = new QLabel(localPanel);
    localPathLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    localPathLabel_->setWordWrap(true);
    localLayout->addWidget(localPathLabel_);

    localModel_ = new QFileSystemModel(this);
    localModel_->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot);
    localModel_->setRootPath(QDir::homePath());
    localView_ = new QListView(localPanel);
    localView_->setModel(localModel_);
    localView_->setViewMode(QListView::ListMode);
    localView_->setSelectionMode(QAbstractItemView::SingleSelection);
    localView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    localView_->setUniformItemSizes(true);
    localLayout->addWidget(localView_, 1);
    auto *uploadButton = new QPushButton(QStringLiteral("↑ Загрузить выбранный файл на сервер"), localPanel);
    localLayout->addWidget(uploadButton);

    auto *remotePanel = new QWidget(splitter);
    auto *remoteLayout = new QVBoxLayout(remotePanel);
    auto *remoteHeader = new QHBoxLayout();
    remoteHeader->addWidget(new QLabel(QStringLiteral("Удалённая файловая система"), remotePanel));
    remoteHeader->addStretch();
    auto *remoteRefreshButton = new QPushButton(QStringLiteral("Обновить"), remotePanel);
    auto *remoteUpButton = new QPushButton(QStringLiteral("↑ Вверх"), remotePanel);
    remoteHeader->addWidget(remoteRefreshButton);
    remoteHeader->addWidget(remoteUpButton);
    remoteLayout->addLayout(remoteHeader);
    remotePathLabel_ = new QLabel(QStringLiteral("Не подключено"), remotePanel);
    remotePathLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    remotePathLabel_->setWordWrap(true);
    remoteLayout->addWidget(remotePathLabel_);
    remoteTable_ = new QTableWidget(remotePanel);
    remoteTable_->setColumnCount(3);
    remoteTable_->setHorizontalHeaderLabels({QStringLiteral("Имя"), QStringLiteral("Тип"), QStringLiteral("Размер")});
    remoteTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    remoteTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    remoteTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    remoteTable_->verticalHeader()->setVisible(false);
    remoteTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    remoteTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    remoteTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    remoteTable_->setAlternatingRowColors(true);
    remoteLayout->addWidget(remoteTable_, 1);
    auto *remoteActions = new QHBoxLayout();
    auto *downloadButton = new QPushButton(QStringLiteral("↓ Скачать выбранный файл"), remotePanel);
    auto *deleteButton = new QPushButton(QStringLiteral("Удалить файл"), remotePanel);
    auto *mkdirButton = new QPushButton(QStringLiteral("Создать каталог"), remotePanel);
    remoteActions->addWidget(downloadButton);
    remoteActions->addWidget(deleteButton);
    remoteActions->addWidget(mkdirButton);
    remoteLayout->addLayout(remoteActions);

    splitter->addWidget(localPanel);
    splitter->addWidget(remotePanel);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    rootLayout->addWidget(splitter, 1);

    auto *logGroup = new QGroupBox(QStringLiteral("Журнал событий"), central);
    auto *logLayout = new QVBoxLayout(logGroup);
    logView_ = new QTextEdit(logGroup);
    logView_->setReadOnly(true);
    logView_->setMaximumHeight(125);
    logLayout->addWidget(logView_);
    rootLayout->addWidget(logGroup);

    setCentralWidget(central);
    statusBar()->showMessage(QStringLiteral("Готов к работе"));

    setLocalPath(QDir::homePath());

    connect(connectButton_, &QPushButton::clicked, this, &MainWindow::onConnectButtonClicked);
    connect(localView_, &QListView::doubleClicked, this, &MainWindow::onLocalDoubleClicked);
    connect(remoteTable_, &QTableWidget::cellDoubleClicked, this, &MainWindow::onRemoteDoubleClicked);
    connect(uploadButton, &QPushButton::clicked, this, &MainWindow::onUploadClicked);
    connect(downloadButton, &QPushButton::clicked, this, &MainWindow::onDownloadClicked);
    connect(deleteButton, &QPushButton::clicked, this, &MainWindow::onDeleteClicked);
    connect(mkdirButton, &QPushButton::clicked, this, &MainWindow::onCreateDirectoryClicked);
    connect(localUpButton, &QPushButton::clicked, this, &MainWindow::onLocalUpClicked);
    connect(remoteUpButton, &QPushButton::clicked, this, &MainWindow::onRemoteUpClicked);
    connect(remoteRefreshButton, &QPushButton::clicked, this, [this]() {
        if (connected_)
            emit requestListDirectory(QString());
    });
}

void MainWindow::onConnectButtonClicked()
{
    if (connected_) {
        emit requestDisconnect();
        return;
    }

    const QString host = hostEdit_->text().trimmed();
    bool portOk = false;
    const uint port = portEdit_->text().trimmed().toUInt(&portOk);
    if (host.isEmpty() || !portOk || port == 0 || port > 65535) {
        QMessageBox::warning(this, QStringLiteral("Параметры подключения"),
                             QStringLiteral("Укажите корректный адрес сервера и порт от 1 до 65535."));
        return;
    }
    if (usernameEdit_->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Параметры подключения"),
                             QStringLiteral("Укажите имя пользователя."));
        return;
    }

    connectButton_->setEnabled(false);
    statusLabel_->setText(QStringLiteral("Подключение..."));
    emit requestConnect(host, static_cast<quint16>(port),
                        usernameEdit_->text(), passwordEdit_->text());
}

void MainWindow::onConnectionStateChanged(bool connected, const QString &message)
{
    connected_ = connected;
    connectButton_->setEnabled(true);
    connectButton_->setText(connected ? QStringLiteral("Отключиться") : QStringLiteral("Подключиться"));
    setConnectionInputsEnabled(!connected);
    statusLabel_->setText(message);
    statusBar()->showMessage(message, 5000);
    if (!connected) {
        remotePath_.clear();
        remotePathLabel_->setText(QStringLiteral("Не подключено"));
        remoteTable_->setRowCount(0);
    }
}

void MainWindow::setConnectionInputsEnabled(bool enabled)
{
    hostEdit_->setEnabled(enabled);
    portEdit_->setEnabled(enabled);
    usernameEdit_->setEnabled(enabled);
    passwordEdit_->setEnabled(enabled);
}

void MainWindow::onRemoteDirectoryLoaded(const QString &path, const QVariantList &entries)
{
    remotePath_ = path;
    remotePathLabel_->setText(path);

    QVariantList sortedEntries = entries;
    std::sort(sortedEntries.begin(), sortedEntries.end(), [](const QVariant &left, const QVariant &right) {
        const QVariantMap a = left.toMap();
        const QVariantMap b = right.toMap();
        const bool aDir = a.value(QStringLiteral("isDir")).toBool();
        const bool bDir = b.value(QStringLiteral("isDir")).toBool();
        if (aDir != bDir)
            return aDir;
        return QString::localeAwareCompare(a.value(QStringLiteral("name")).toString(),
                                           b.value(QStringLiteral("name")).toString()) < 0;
    });

    remoteTable_->setRowCount(0);
    for (const QVariant &value : sortedEntries) {
        const QVariantMap entry = value.toMap();
        const QString name = entry.value(QStringLiteral("name")).toString();
        const bool isDirectory = entry.value(QStringLiteral("isDir")).toBool();
        const qint64 size = entry.value(QStringLiteral("size")).toLongLong();
        const int row = remoteTable_->rowCount();
        remoteTable_->insertRow(row);

        auto *nameItem = new QTableWidgetItem(isDirectory ? QStringLiteral("📁  ") + name : name);
        nameItem->setData(Qt::UserRole, name);
        nameItem->setData(Qt::UserRole + 1, isDirectory);
        remoteTable_->setItem(row, 0, nameItem);
        remoteTable_->setItem(row, 1, new QTableWidgetItem(isDirectory ? QStringLiteral("Каталог") : QStringLiteral("Файл")));
        remoteTable_->setItem(row, 2, new QTableWidgetItem(isDirectory ? QStringLiteral("—") : formatSize(size)));
    }
}

void MainWindow::onRemoteDoubleClicked(int row, int column)
{
    Q_UNUSED(column);
    if (!connected_ || row < 0)
        return;
    QTableWidgetItem *item = remoteTable_->item(row, 0);
    if (!item || !item->data(Qt::UserRole + 1).toBool())
        return;

    const QString name = item->data(Qt::UserRole).toString();
    QString nextPath;
    if (remotePath_.isEmpty() || remotePath_ == QStringLiteral("/"))
        nextPath = QStringLiteral("/") + name;
    else
        nextPath = QDir::cleanPath(remotePath_ + QStringLiteral("/") + name);
    emit requestListDirectory(nextPath);
}

void MainWindow::onLocalDoubleClicked(const QModelIndex &index)
{
    if (!index.isValid())
        return;
    const QString path = localModel_->filePath(index);
    const QFileInfo info(path);
    if (info.isDir())
        setLocalPath(path);
}

void MainWindow::onUploadClicked()
{
    if (!connected_) {
        QMessageBox::information(this, QStringLiteral("Нет подключения"), QStringLiteral("Сначала подключитесь к FTP-серверу."));
        return;
    }
    const QString path = selectedLocalPath();
    if (path.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Файл не выбран"), QStringLiteral("Выберите файл в левой панели."));
        return;
    }
    const QFileInfo info(path);
    if (!info.isFile()) {
        QMessageBox::warning(this, QStringLiteral("Загрузка файла"), QStringLiteral("Загружать можно только файлы, не каталоги."));
        return;
    }
    emit requestUpload(path, info.fileName());
}

void MainWindow::onDownloadClicked()
{
    if (!connected_) {
        QMessageBox::information(this, QStringLiteral("Нет подключения"), QStringLiteral("Сначала подключитесь к FTP-серверу."));
        return;
    }
    const QString name = selectedRemoteName();
    if (name.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Файл не выбран"), QStringLiteral("Выберите файл в правой панели."));
        return;
    }
    if (selectedRemoteIsDirectory()) {
        QMessageBox::warning(this, QStringLiteral("Скачивание каталога"), QStringLiteral("В этой версии поддерживается скачивание отдельных файлов."));
        return;
    }

    const QString destination = QDir(localPath_).filePath(name);
    if (QFileInfo::exists(destination)) {
        const auto answer = QMessageBox::question(this, QStringLiteral("Файл существует"),
                                                  QStringLiteral("Файл «%1» уже существует. Перезаписать его?").arg(name),
                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }
    emit requestDownload(name, destination);
}

void MainWindow::onDeleteClicked()
{
    if (!connected_)
        return;
    const QString name = selectedRemoteName();
    if (name.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Файл не выбран"), QStringLiteral("Выберите файл в правой панели."));
        return;
    }
    if (selectedRemoteIsDirectory()) {
        QMessageBox::warning(this, QStringLiteral("Удаление каталога"), QStringLiteral("Удаление каталогов не реализовано. Можно удалять только файлы."));
        return;
    }
    const auto answer = QMessageBox::question(this, QStringLiteral("Подтверждение удаления"),
                                              QStringLiteral("Удалить удалённый файл «%1»?").arg(name),
                                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer == QMessageBox::Yes)
        emit requestDelete(name);
}

void MainWindow::onCreateDirectoryClicked()
{
    if (!connected_)
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("Создание каталога"),
                                                QStringLiteral("Имя нового каталога:"),
                                                QLineEdit::Normal, QString(), &ok).trimmed();
    if (ok && !name.isEmpty())
        emit requestCreateDirectory(name);
}

void MainWindow::onLocalUpClicked()
{
    QDir directory(localPath_);
    if (directory.cdUp())
        setLocalPath(directory.absolutePath());
    else
        driveBox_->showPopup();
}

void MainWindow::onRemoteUpClicked()
{
    if (!connected_ || remotePath_.isEmpty())
        return;
    const QString parent = QDir::cleanPath(remotePath_ + QStringLiteral("/.."));
    emit requestListDirectory(parent);
}

void MainWindow::setLocalPath(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isDir())
        return;
    localPath_ = QDir(path).absolutePath();
    localPathLabel_->setText(localPath_);
    localView_->setRootIndex(localModel_->index(localPath_));

    const int driveIndex = driveBox_->findData(QDir(localPath_).rootPath());
    if (driveIndex >= 0)
        driveBox_->setCurrentIndex(driveIndex);
}

QString MainWindow::selectedLocalPath() const
{
    const QModelIndex index = localView_->currentIndex();
    return index.isValid() ? localModel_->filePath(index) : QString();
}

QString MainWindow::selectedRemoteName() const
{
    const int row = remoteTable_->currentRow();
    if (row < 0 || !remoteTable_->item(row, 0))
        return {};
    return remoteTable_->item(row, 0)->data(Qt::UserRole).toString();
}

bool MainWindow::selectedRemoteIsDirectory() const
{
    const int row = remoteTable_->currentRow();
    if (row < 0 || !remoteTable_->item(row, 0))
        return false;
    return remoteTable_->item(row, 0)->data(Qt::UserRole + 1).toBool();
}

void MainWindow::onLogMessage(const QString &message)
{
    const QString line = QStringLiteral("[%1] %2")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")), message);
    logView_->append(line.toHtmlEscaped());
    appendLogToFile(line);
}

void MainWindow::appendLogToFile(const QString &line)
{
    if (logFilePath_.isEmpty())
        return;
    QFile file(logFilePath_);
    if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        file.write(line.toUtf8());
        file.write("\n");
    }
}

void MainWindow::onOperationFinished(const QString &message)
{
    statusBar()->showMessage(message, 7000);
}

void MainWindow::onErrorOccurred(const QString &message)
{
    statusBar()->showMessage(message, 10000);
    QMessageBox::warning(this, QStringLiteral("Ошибка FTP-клиента"), message);
}

QString MainWindow::formatSize(qint64 size)
{
    if (size < 0)
        return QStringLiteral("—");
    static const QStringList units = {QStringLiteral("Б"), QStringLiteral("КБ"), QStringLiteral("МБ"), QStringLiteral("ГБ"), QStringLiteral("ТБ")};
    double value = static_cast<double>(size);
    int unit = 0;
    while (value >= 1024.0 && unit < units.size() - 1) {
        value /= 1024.0;
        ++unit;
    }
    return QStringLiteral("%1 %2").arg(value, 0, 'f', unit == 0 ? 0 : 1).arg(units.at(unit));
}
