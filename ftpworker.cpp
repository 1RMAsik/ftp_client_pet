#include "ftpworker.h"
#include "ftpclient.h"

FtpWorker::FtpWorker(QObject *parent)
    : QObject(parent)
{
}

FtpWorker::~FtpWorker() = default;

bool FtpWorker::ensureConnected()
{
    if (client_ && client_->isConnected())
        return true;
    emit errorOccurred(QStringLiteral("Сначала подключитесь к FTP-серверу."));
    return false;
}

void FtpWorker::reportError(const QString &context)
{
    const QString detail = client_ ? client_->lastError() : QStringLiteral("FTP-клиент не инициализирован.");
    const QString message = context.isEmpty() ? detail : context + QStringLiteral(": ") + detail;
    emit logMessage(QStringLiteral("ОШИБКА: ") + message);
    emit errorOccurred(message);
}

void FtpWorker::connectToServer(const QString &host, quint16 port,
                                const QString &username, const QString &password)
{
    client_.reset(new FtpClient());
    emit logMessage(QStringLiteral("Подключение к %1:%2...").arg(host).arg(port));

    if (!client_->connectToServer(host, port, username, password, false)) {
        reportError(QStringLiteral("Не удалось подключиться"));
        emit connectionStateChanged(false, QStringLiteral("Ошибка подключения"));
        client_.reset();
        return;
    }

    emit logMessage(QStringLiteral("Подключение установлено."));
    emit connectionStateChanged(true, QStringLiteral("Подключено"));
    loadDirectory(QString());
}

void FtpWorker::disconnectFromServer()
{
    if (client_)
        client_->disconnectFromServer();
    client_.reset();
    emit logMessage(QStringLiteral("Соединение закрыто."));
    emit connectionStateChanged(false, QStringLiteral("Не подключено"));
}

void FtpWorker::listDirectory(const QString &path)
{
    if (!ensureConnected())
        return;
    loadDirectory(path);
}

void FtpWorker::loadDirectory(const QString &path)
{
    if (!client_ || !client_->isConnected())
        return;

    QString currentPath;
    QVariantList entries;
    if (!client_->listDirectory(path, &currentPath, &entries)) {
        reportError(QStringLiteral("Не удалось получить список каталога"));
        return;
    }

    emit directoryLoaded(currentPath, entries);
    emit logMessage(QStringLiteral("Каталог %1: найдено элементов — %2.")
                        .arg(currentPath).arg(entries.size()));
}

void FtpWorker::downloadFile(const QString &remoteName, const QString &localPath)
{
    if (!ensureConnected())
        return;
    emit logMessage(QStringLiteral("Скачивание «%1» → %2...").arg(remoteName, localPath));
    if (!client_->downloadFile(remoteName, localPath)) {
        reportError(QStringLiteral("Ошибка скачивания файла"));
        return;
    }
    emit logMessage(QStringLiteral("Файл скачан: %1").arg(localPath));
    emit operationFinished(QStringLiteral("Файл успешно скачан: %1").arg(remoteName));
    loadDirectory(QString());
}

void FtpWorker::uploadFile(const QString &localPath, const QString &remoteName)
{
    if (!ensureConnected())
        return;
    emit logMessage(QStringLiteral("Загрузка %1 → «%2»...").arg(localPath, remoteName));
    if (!client_->uploadFile(localPath, remoteName)) {
        reportError(QStringLiteral("Ошибка загрузки файла"));
        return;
    }
    emit logMessage(QStringLiteral("Файл загружен: %1").arg(remoteName));
    emit operationFinished(QStringLiteral("Файл успешно загружен: %1").arg(remoteName));
    loadDirectory(QString());
}

void FtpWorker::deleteFile(const QString &remoteName)
{
    if (!ensureConnected())
        return;
    if (!client_->deleteFile(remoteName)) {
        reportError(QStringLiteral("Не удалось удалить файл"));
        return;
    }
    emit logMessage(QStringLiteral("Удалён удалённый файл: %1").arg(remoteName));
    emit operationFinished(QStringLiteral("Файл удалён: %1").arg(remoteName));
    loadDirectory(QString());
}

void FtpWorker::createDirectory(const QString &directoryName)
{
    if (!ensureConnected())
        return;
    if (!client_->createDirectory(directoryName)) {
        reportError(QStringLiteral("Не удалось создать каталог"));
        return;
    }
    emit logMessage(QStringLiteral("Создан удалённый каталог: %1").arg(directoryName));
    emit operationFinished(QStringLiteral("Каталог создан: %1").arg(directoryName));
    loadDirectory(QString());
}

void FtpWorker::shutdown()
{
    if (client_)
        client_->disconnectFromServer();
    client_.reset();
}
