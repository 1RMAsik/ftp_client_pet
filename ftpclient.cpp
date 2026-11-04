#include "ftpclient.h"

#include <QElapsedTimer>
#include <QFile>
#include <QHostAddress>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

FtpClient::FtpClient() = default;

FtpClient::~FtpClient()
{
    disconnectFromServer();
}

bool FtpClient::isConnected() const
{
    return controlSocket_.state() == QAbstractSocket::ConnectedState;
}

QString FtpClient::lastError() const
{
    return lastError_;
}

bool FtpClient::connectToServer(const QString &host, quint16 port,
                                const QString &username, const QString &password,
                                bool useTls)
{
    lastError_.clear();
    tlsActive_ = false;
    if (username.isEmpty() || username.contains(QLatin1Char('\r')) || username.contains(QLatin1Char('\n'))
        || password.contains(QLatin1Char('\r')) || password.contains(QLatin1Char('\n'))) {
        lastError_ = QStringLiteral("Имя пользователя или пароль содержат недопустимые символы.");
        return false;
    }
    disconnectFromServer();

    controlSocket_.connectToHost(host, port);
    if (!controlSocket_.waitForConnected(timeoutMs_)) {
        lastError_ = QStringLiteral("Не удалось подключиться к %1:%2: %3")
                         .arg(host).arg(port).arg(controlSocket_.errorString());
        return false;
    }

    int code = 0;
    QString reply = readReply(&code);
    if (!checkReply(code, {220}, QStringLiteral("Установление FTP-соединения"), reply))
        return false;

    if (useTls) {
        if (!QSslSocket::supportsSsl()) {
            lastError_ = QStringLiteral("TLS недоступен: не найдены библиотеки OpenSSL.");
            return false;
        }
        if (!sendCommand(QStringLiteral("AUTH TLS"), &code, &reply))
            return false;
        if (!checkReply(code, {234}, QStringLiteral("Включение TLS (AUTH TLS)"), reply))
            return false;
        if (!startTls(controlSocket_, QStringLiteral("управляющий канал")))
            return false;
        tlsActive_ = true;
    }

    if (!sendCommand(QStringLiteral("USER ") + username, &code, &reply))
        return false;

    if (code == 331) {
        if (!sendCommand(QStringLiteral("PASS ") + password, &code, &reply))
            return false;
        if (!checkReply(code, {230, 202}, QStringLiteral("Авторизация"), reply))
            return false;
    } else if (!checkReply(code, {230, 202}, QStringLiteral("Авторизация"), reply)) {
        return false;
    }

    if (tlsActive_) {
        if (!sendCommand(QStringLiteral("PBSZ 0"), &code, &reply)) return false;
        if (!checkReply(code, {200}, QStringLiteral("PBSZ"), reply)) return false;
        if (!sendCommand(QStringLiteral("PROT P"), &code, &reply)) return false;
        if (!checkReply(code, {200}, QStringLiteral("PROT P"), reply)) return false;
    }

    if (!sendCommand(QStringLiteral("TYPE I"), &code, &reply))
        return false;
    if (!checkReply(code, {200}, QStringLiteral("Переключение в бинарный режим"), reply))
        return false;

    return true;
}

void FtpClient::disconnectFromServer()
{
    if (controlSocket_.state() == QAbstractSocket::ConnectedState) {
        // QUIT is best-effort: disconnect even if the server does not reply.
        controlSocket_.write("QUIT\r\n");
        controlSocket_.waitForBytesWritten(500);
        controlSocket_.disconnectFromHost();
        if (controlSocket_.state() != QAbstractSocket::UnconnectedState)
            controlSocket_.waitForDisconnected(1000);
    }
    if (controlSocket_.state() != QAbstractSocket::UnconnectedState)
        controlSocket_.abort();
    tlsActive_ = false;
}

bool FtpClient::startTls(QSslSocket &socket, const QString &what)
{
    socket.ignoreSslErrors();
    socket.startClientEncryption();
    if (!socket.waitForEncrypted(timeoutMs_)) {
        lastError_ = QStringLiteral("Не удалось установить TLS (%1): %2")
                .arg(what, socket.errorString());
        return false;
    }
    return true;
}

bool FtpClient::secureDataSocket(QSslSocket &dataSocket)
{
    if (!tlsActive_)
        return true;
    return startTls(dataSocket, QStringLiteral("канал данных"));
}

QString FtpClient::readReply(int *replyCode)
{
    if (replyCode)
        *replyCode = -1;

    QStringList lines;
    int firstCode = -1;
    bool multiline = false;
    QElapsedTimer timer;
    timer.start();

    while (timer.elapsed() < timeoutMs_) {
        if (controlSocket_.canReadLine()) {
            const QString line = QString::fromUtf8(controlSocket_.readLine()).trimmed();
            if (!line.isEmpty())
                lines.append(line);

            if (firstCode < 0) {
                static const QRegularExpression startPattern(QStringLiteral("^(\\d{3})([- ])"));
                const auto match = startPattern.match(line);
                if (!match.hasMatch())
                    continue;
                firstCode = match.captured(1).toInt();
                multiline = match.captured(2) == QStringLiteral("-");
                if (!multiline)
                    break;
            } else if (multiline && line.startsWith(QString::number(firstCode) + QLatin1Char(' '))) {
                break;
            }
            continue;
        }

        const int remaining = timeoutMs_ - static_cast<int>(timer.elapsed());
        if (remaining <= 0 || !controlSocket_.waitForReadyRead(remaining))
            break;
    }

    if (replyCode)
        *replyCode = firstCode;

    if (lines.isEmpty()) {
        lastError_ = QStringLiteral("Таймаут ожидания ответа FTP-сервера.");
        return {};
    }
    return lines.join(QLatin1Char('\n'));
}

bool FtpClient::sendCommand(const QString &command, int *replyCode, QString *replyText)
{
    if (!isConnected()) {
        lastError_ = QStringLiteral("Нет соединения с FTP-сервером.");
        return false;
    }
    if (command.contains(QLatin1Char('\r')) || command.contains(QLatin1Char('\n'))) {
        lastError_ = QStringLiteral("Команда содержит недопустимые символы перевода строки.");
        return false;
    }

    const QByteArray data = command.toUtf8() + "\r\n";
    if (controlSocket_.write(data) == -1 || !controlSocket_.waitForBytesWritten(timeoutMs_)) {
        lastError_ = QStringLiteral("Не удалось отправить FTP-команду: %1")
                         .arg(controlSocket_.errorString());
        return false;
    }

    int code = -1;
    const QString reply = readReply(&code);
    if (replyText)
        *replyText = reply;
    if (replyCode)
        *replyCode = code;
    if (code < 0) {
        if (lastError_.isEmpty())
            lastError_ = QStringLiteral("FTP-сервер не вернул корректный ответ.");
        return false;
    }
    return true;
}

bool FtpClient::checkReply(int code, const QList<int> &acceptedCodes,
                           const QString &operation, const QString &replyText)
{
    if (acceptedCodes.contains(code))
        return true;

    lastError_ = QStringLiteral("Ошибка операции «%1» (код %2): %3")
                     .arg(operation).arg(code).arg(replyText.trimmed());
    return false;
}

bool FtpClient::isSafeArgument(const QString &argument, const QString &label)
{
    if (argument.isEmpty() || argument.contains(QLatin1Char('\r'))
        || argument.contains(QLatin1Char('\n'))) {
        lastError_ = QStringLiteral("Некорректное имя: %1.").arg(label);
        return false;
    }
    return true;
}

bool FtpClient::isSafeName(const QString &name, const QString &label)
{
    if (!isSafeArgument(name, label))
        return false;
    if (name == QStringLiteral(".") || name == QStringLiteral("..")
        || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\'))) {
        lastError_ = QStringLiteral("В имени %1 нельзя использовать путь или переход в другой каталог.").arg(label);
        return false;
    }
    return true;
}

bool FtpClient::getWorkingDirectory(QString *path)
{
    int code = -1;
    QString reply;
    if (!sendCommand(QStringLiteral("PWD"), &code, &reply))
        return false;
    if (!checkReply(code, {257}, QStringLiteral("Получение текущего каталога"), reply))
        return false;

    static const QRegularExpression pathPattern(QStringLiteral("\"([^\"]*)\""));
    const auto match = pathPattern.match(reply);
    if (match.hasMatch()) {
        *path = match.captured(1);
        return true;
    }

    lastError_ = QStringLiteral("Не удалось разобрать ответ PWD: %1").arg(reply);
    return false;
}

bool FtpClient::openPassiveDataConnection(QSslSocket &dataSocket)
{
    int code = -1;
    QString reply;
    if (!sendCommand(QStringLiteral("PASV"), &code, &reply))
        return false;
    if (!checkReply(code, {227}, QStringLiteral("Режим пассивного соединения (PASV)"), reply))
        return false;

    static const QRegularExpression pasvPattern(
        QStringLiteral("\\((\\d{1,3}),(\\d{1,3}),(\\d{1,3}),(\\d{1,3}),(\\d{1,3}),(\\d{1,3})\\)"));
    const auto match = pasvPattern.match(reply);
    if (!match.hasMatch()) {
        lastError_ = QStringLiteral("Не удалось разобрать адрес PASV: %1").arg(reply);
        return false;
    }

    const QString ipText = QStringLiteral("%1.%2.%3.%4")
                               .arg(match.captured(1))
                               .arg(match.captured(2))
                               .arg(match.captured(3))
                               .arg(match.captured(4));
    bool firstOk = false;
    bool secondOk = false;
    const int high = match.captured(5).toInt(&firstOk);
    const int low = match.captured(6).toInt(&secondOk);
    if (!firstOk || !secondOk || high < 0 || high > 255 || low < 0 || low > 255) {
        lastError_ = QStringLiteral("Некорректный порт в ответе PASV: %1").arg(reply);
        return false;
    }

    QHostAddress dataHost(ipText);
    if (dataHost.isNull() || dataHost.toString() == QStringLiteral("0.0.0.0"))
        dataHost = controlSocket_.peerAddress();

    const quint16 dataPort = static_cast<quint16>(high * 256 + low);
    dataSocket.connectToHost(dataHost, dataPort);
    if (!dataSocket.waitForConnected(timeoutMs_)) {
        lastError_ = QStringLiteral("Не удалось открыть data-соединение %1:%2: %3")
                         .arg(dataHost.toString()).arg(dataPort).arg(dataSocket.errorString());
        return false;
    }
    return true;
}

bool FtpClient::receiveData(QSslSocket &dataSocket, QByteArray *buffer)
{
    buffer->clear();
    while (true) {
        if (dataSocket.bytesAvailable() > 0)
            buffer->append(dataSocket.readAll());

        if (dataSocket.state() == QAbstractSocket::UnconnectedState) {
            if (dataSocket.bytesAvailable() > 0)
                buffer->append(dataSocket.readAll());
            return true;
        }

        if (!dataSocket.waitForReadyRead(30000)) {
            if (dataSocket.state() == QAbstractSocket::UnconnectedState) {
                if (dataSocket.bytesAvailable() > 0)
                    buffer->append(dataSocket.readAll());
                return true;
            }
            lastError_ = QStringLiteral("Таймаут при получении данных от FTP-сервера.");
            dataSocket.abort();
            return false;
        }
    }
}

bool FtpClient::receiveFile(QSslSocket &dataSocket, QFile &file)
{
    while (true) {
        if (dataSocket.bytesAvailable() > 0) {
            const QByteArray chunk = dataSocket.readAll();
            if (file.write(chunk) != chunk.size()) {
                lastError_ = QStringLiteral("Ошибка записи файла %1: %2")
                                 .arg(file.fileName(), file.errorString());
                dataSocket.abort();
                return false;
            }
        }

        if (dataSocket.state() == QAbstractSocket::UnconnectedState) {
            if (dataSocket.bytesAvailable() > 0) {
                const QByteArray chunk = dataSocket.readAll();
                if (file.write(chunk) != chunk.size()) {
                    lastError_ = QStringLiteral("Ошибка записи файла %1: %2")
                                     .arg(file.fileName(), file.errorString());
                    return false;
                }
            }
            return true;
        }

        if (!dataSocket.waitForReadyRead(30000)) {
            if (dataSocket.state() == QAbstractSocket::UnconnectedState)
                continue;
            lastError_ = QStringLiteral("Таймаут при скачивании файла.");
            dataSocket.abort();
            return false;
        }
    }
}

bool FtpClient::listDirectory(const QString &path, QString *currentPath, QVariantList *entries)
{
    if (!path.trimmed().isEmpty()) {
        if (!isSafeArgument(path, QStringLiteral("путь каталога")))
            return false;
        int code = -1;
        QString reply;
        if (!sendCommand(QStringLiteral("CWD ") + path, &code, &reply))
            return false;
        if (!checkReply(code, {250}, QStringLiteral("Переход в каталог"), reply))
            return false;
    }

    QString pwd;
    if (!getWorkingDirectory(&pwd))
        return false;

    QSslSocket dataSocket;
    if (!openPassiveDataConnection(dataSocket))
        return false;

    int code = -1;
    QString reply;
    if (!sendCommand(QStringLiteral("LIST"), &code, &reply)) {
        dataSocket.abort();
        return false;
    }
    if (!checkReply(code, {125, 150}, QStringLiteral("Получение списка файлов"), reply)) {
        dataSocket.abort();
        return false;
    }
    if (!secureDataSocket(dataSocket)) { dataSocket.abort(); return false; }

    QByteArray listing;
    if (!receiveData(dataSocket, &listing))
        return false;

    int finalCode = -1;
    const QString finalReply = readReply(&finalCode);
    if (!checkReply(finalCode, {226, 250}, QStringLiteral("Завершение получения списка"), finalReply))
        return false;
    closeDataSocket(dataSocket);

    if (currentPath)
        *currentPath = pwd;
    if (entries)
        *entries = parseListEntries(listing);
    return true;
}

bool FtpClient::downloadFile(const QString &remoteName, const QString &localPath)
{
    if (!isSafeName(remoteName, QStringLiteral("удалённого файла")))
        return false;

    QFile file(localPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        lastError_ = QStringLiteral("Не удалось создать локальный файл %1: %2")
                         .arg(localPath, file.errorString());
        return false;
    }

    QSslSocket dataSocket;
    if (!openPassiveDataConnection(dataSocket)) {
        file.close();
        return false;
    }

    int code = -1;
    QString reply;
    if (!sendCommand(QStringLiteral("RETR ") + remoteName, &code, &reply)) {
        dataSocket.abort();
        file.close();
        return false;
    }
    if (!checkReply(code, {125, 150}, QStringLiteral("Скачивание файла"), reply)) {
        dataSocket.abort();
        file.close();
        return false;
    }
    if (!secureDataSocket(dataSocket)) { dataSocket.abort(); file.close(); return false; }

    const bool received = receiveFile(dataSocket, file);
    file.close();
    if (!received)
        return false;

    int finalCode = -1;
    const QString finalReply = readReply(&finalCode);
    return checkReply(finalCode, {226, 250}, QStringLiteral("Завершение скачивания"), finalReply);
    closeDataSocket(dataSocket);
}

bool FtpClient::uploadFile(const QString &localPath, const QString &remoteName)
{
    if (!isSafeName(remoteName, QStringLiteral("удалённого файла")))
        return false;

    QFile file(localPath);
    if (!file.open(QIODevice::ReadOnly)) {
        lastError_ = QStringLiteral("Не удалось открыть локальный файл %1: %2")
                         .arg(localPath, file.errorString());
        return false;
    }

    QSslSocket dataSocket;
    if (!openPassiveDataConnection(dataSocket))
        return false;

    int code = -1;
    QString reply;
    if (!sendCommand(QStringLiteral("STOR ") + remoteName, &code, &reply)) {
        dataSocket.abort();
        return false;
    }
    if (!checkReply(code, {125, 150}, QStringLiteral("Загрузка файла"), reply)) {
        dataSocket.abort();
        return false;
    }
    if (!secureDataSocket(dataSocket)) { dataSocket.abort(); return false; }

    while (!file.atEnd()) {
        const QByteArray chunk = file.read(64 * 1024);
        if (chunk.isEmpty() && file.error() != QFileDevice::NoError) {
            lastError_ = QStringLiteral("Ошибка чтения файла %1: %2")
                             .arg(localPath, file.errorString());
            dataSocket.abort();
            return false;
        }
        qint64 offset = 0;
        while (offset < chunk.size()) {
            const qint64 written = dataSocket.write(chunk.constData() + offset,
                                                    chunk.size() - offset);
            if (written < 0 || !dataSocket.waitForBytesWritten(timeoutMs_)) {
                lastError_ = QStringLiteral("Ошибка передачи файла на FTP-сервер: %1")
                                 .arg(dataSocket.errorString());
                dataSocket.abort();
                return false;
            }
            offset += written;
        }
    }

    dataSocket.disconnectFromHost();
    if (dataSocket.state() != QAbstractSocket::UnconnectedState)
        dataSocket.waitForDisconnected(5000);

    int finalCode = -1;
    const QString finalReply = readReply(&finalCode);
    return checkReply(finalCode, {226, 250}, QStringLiteral("Завершение загрузки"), finalReply);
}

bool FtpClient::deleteFile(const QString &remoteName)
{
    if (!isSafeName(remoteName, QStringLiteral("удалённого файла")))
        return false;
    int code = -1;
    QString reply;
    if (!sendCommand(QStringLiteral("DELE ") + remoteName, &code, &reply))
        return false;
    return checkReply(code, {250}, QStringLiteral("Удаление файла"), reply);
}

bool FtpClient::createDirectory(const QString &directoryName)
{
    if (!isSafeName(directoryName, QStringLiteral("каталога")))
        return false;
    int code = -1;
    QString reply;
    if (!sendCommand(QStringLiteral("MKD ") + directoryName, &code, &reply))
        return false;
    return checkReply(code, {257, 250}, QStringLiteral("Создание каталога"), reply);
}

QVariantList FtpClient::parseListEntries(const QByteArray &listing)
{
    QVariantList entries;
    const QString text = QString::fromUtf8(listing);
    const QStringList lines = text.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts);

    static const QRegularExpression unixPattern(
        QStringLiteral("^([bcdlps-][rwxstST-]{9})\\s+\\d+\\s+\\S+\\s+\\S+\\s+(\\d+)\\s+\\S+\\s+\\d{1,2}\\s+(?:[\\d:]{4,5}|\\d{4})\\s+(.+)$"));
    static const QRegularExpression windowsPattern(
        QStringLiteral("^\\d{2}-\\d{2}-\\d{2,4}\\s+\\d{2}:\\d{2}(?:AM|PM)\\s+(<DIR>|\\d+)\\s+(.+)$"),
        QRegularExpression::CaseInsensitiveOption);

    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;

        QString name;
        bool isDirectory = false;
        qint64 size = 0;
        const auto unixMatch = unixPattern.match(line);
        if (unixMatch.hasMatch()) {
            isDirectory = unixMatch.captured(1).startsWith(QLatin1Char('d'));
            bool sizeOk = false;
            size = unixMatch.captured(2).toLongLong(&sizeOk);
            if (!sizeOk)
                size = 0;
            name = unixMatch.captured(3).trimmed();
        } else {
            const auto windowsMatch = windowsPattern.match(line);
            if (!windowsMatch.hasMatch())
                continue;
            const QString sizeOrDir = windowsMatch.captured(1);
            isDirectory = sizeOrDir.compare(QStringLiteral("<DIR>"), Qt::CaseInsensitive) == 0;
            if (!isDirectory) {
                bool sizeOk = false;
                size = sizeOrDir.toLongLong(&sizeOk);
                if (!sizeOk)
                    size = 0;
            }
            name = windowsMatch.captured(2).trimmed();
        }

        if (name.isEmpty() || name == QStringLiteral(".") || name == QStringLiteral(".."))
            continue;

        QVariantMap entry;
        entry.insert(QStringLiteral("name"), name);
        entry.insert(QStringLiteral("isDir"), isDirectory);
        entry.insert(QStringLiteral("size"), size);
        entries.append(entry);
    }
    return entries;
}

void FtpClient::closeDataSocket(QSslSocket &socket)
{
    if (socket.state() == QAbstractSocket::ConnectedState) {
        socket.disconnectFromHost();   // отправляет close_notify
        if (socket.state() != QAbstractSocket::UnconnectedState)
            socket.waitForDisconnected(3000);
    }
}