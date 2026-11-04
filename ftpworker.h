#ifndef FTPWORKER_H
#define FTPWORKER_H

#include <QObject>
#include <QVariantList>
#include <memory>

class FtpClient;

class FtpWorker : public QObject
{
    Q_OBJECT
public:
    explicit FtpWorker(QObject *parent = nullptr);
    ~FtpWorker() override;

public slots:
    void connectToServer(const QString &host, quint16 port,
                         const QString &username, const QString &password);
    void disconnectFromServer();
    void listDirectory(const QString &path);
    void downloadFile(const QString &remoteName, const QString &localPath);
    void uploadFile(const QString &localPath, const QString &remoteName);
    void deleteFile(const QString &remoteName);
    void createDirectory(const QString &directoryName);
    void shutdown();

signals:
    void logMessage(const QString &message);
    void connectionStateChanged(bool connected, const QString &message);
    void directoryLoaded(const QString &path, const QVariantList &entries);
    void operationFinished(const QString &message);
    void errorOccurred(const QString &message);

private:
    std::unique_ptr<FtpClient> client_;
    bool ensureConnected();
    void loadDirectory(const QString &path);
    void reportError(const QString &context);
};

#endif // FTPWORKER_H
