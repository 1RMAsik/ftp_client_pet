#ifndef FTPCLIENT_H
#define FTPCLIENT_H

#include <QByteArray>
#include <QHostAddress>
#include <QList>
#include <QString>
#include <QTcpSocket>
#include <QSslSocket>
#include <QVariantList>

class QFile;

class FtpClient
{
public:
    FtpClient();
    ~FtpClient();

    bool connectToServer(const QString &host, quint16 port,
                         const QString &username, const QString &password,
                         bool useTls= true);
    void disconnectFromServer();
    bool isConnected() const;

    bool listDirectory(const QString &path, QString *currentPath, QVariantList *entries);
    bool downloadFile(const QString &remoteName, const QString &localPath);
    bool uploadFile(const QString &localPath, const QString &remoteName);
    bool deleteFile(const QString &remoteName);
    bool createDirectory(const QString &directoryName);

    QString lastError() const;

    // Parses common UNIX and Windows-style FTP LIST responses.
    static QVariantList parseListEntries(const QByteArray &listing);

private:
    QSslSocket controlSocket_;
    QString lastError_;
    int timeoutMs_ = 10000;
    bool tlsActive_ = false;

    QString readReply(int *replyCode = nullptr);
    bool sendCommand(const QString &command, int *replyCode = nullptr,
                     QString *replyText = nullptr);
    bool checkReply(int code, const QList<int> &acceptedCodes,
                    const QString &operation, const QString &replyText);
    bool startTls(QSslSocket &socket, const QString &what);
    bool secureDataSocket(QSslSocket &dataSocket);
    bool openPassiveDataConnection(QSslSocket &dataSocket);
    bool receiveData(QSslSocket &dataSocket, QByteArray *buffer);
    bool receiveFile(QSslSocket &dataSocket, QFile &file);
    bool isSafeArgument(const QString &argument, const QString &label);
    bool isSafeName(const QString &name, const QString &label);
    bool getWorkingDirectory(QString *path);
    void closeDataSocket(QSslSocket &socket);
};

#endif // FTPCLIENT_H
