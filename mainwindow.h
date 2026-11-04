#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QVariantList>
#include <QThread>
#include <QComboBox>

class QModelIndex;
class QLineEdit;
class QPushButton;
class QLabel;
class QListView;
class QTableWidget;
class QFileSystemModel;
class QTextEdit;
class FtpWorker;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

signals:
    void requestConnect(const QString &host, quint16 port,
                        const QString &username, const QString &password);
    void requestDisconnect();
    void requestListDirectory(const QString &path);
    void requestDownload(const QString &remoteName, const QString &localPath);
    void requestUpload(const QString &localPath, const QString &remoteName);
    void requestDelete(const QString &remoteName);
    void requestCreateDirectory(const QString &directoryName);

private slots:
    void onConnectButtonClicked();
    void onConnectionStateChanged(bool connected, const QString &message);
    void onRemoteDirectoryLoaded(const QString &path, const QVariantList &entries);
    void onRemoteDoubleClicked(int row, int column);
    void onLocalDoubleClicked(const QModelIndex &index);
    void onUploadClicked();
    void onDownloadClicked();
    void onDeleteClicked();
    void onCreateDirectoryClicked();
    void onLocalUpClicked();
    void onRemoteUpClicked();
    void onLogMessage(const QString &message);
    void onOperationFinished(const QString &message);
    void onErrorOccurred(const QString &message);

private:
    QLineEdit *hostEdit_ = nullptr;
    QLineEdit *portEdit_ = nullptr;
    QLineEdit *usernameEdit_ = nullptr;
    QLineEdit *passwordEdit_ = nullptr;
    QPushButton *connectButton_ = nullptr;
    QLabel *statusLabel_ = nullptr;

    QLabel *localPathLabel_ = nullptr;
    QLabel *remotePathLabel_ = nullptr;
    QListView *localView_ = nullptr;
    QTableWidget *remoteTable_ = nullptr;
    QFileSystemModel *localModel_ = nullptr;
    QTextEdit *logView_ = nullptr;

    QString localPath_;
    QString remotePath_;
    QString logFilePath_;
    QThread workerThread_;
    FtpWorker *worker_ = nullptr;
    QComboBox *driveBox_ = nullptr;
    bool connected_ = false;

    void buildUi();
    void setConnectionInputsEnabled(bool enabled);
    QString selectedLocalPath() const;
    QString selectedRemoteName() const;
    bool selectedRemoteIsDirectory() const;
    void setLocalPath(const QString &path);
    void appendLogToFile(const QString &line);
    static QString formatSize(qint64 size);
};

#endif
