#include "../ftpclient.h"

#include <QtTest>

class FtpClientParserTest : public QObject
{
    Q_OBJECT
private slots:
    void parsesUnixDirectoryAndFile();
    void parsesWindowsListing();
    void ignoresDotEntriesAndUnrecognizedLines();
};

void FtpClientParserTest::parsesUnixDirectoryAndFile()
{
    const QByteArray input =
        "drwxr-xr-x 2 owner group 4096 Oct 08 11:20 documents\r\n"
        "-rw-r--r-- 1 owner group 1536 Oct 08 11:21 report final.txt\r\n";
    const QVariantList entries = FtpClient::parseListEntries(input);
    QCOMPARE(entries.size(), 2);

    const QVariantMap directory = entries.at(0).toMap();
    QCOMPARE(directory.value(QStringLiteral("name")).toString(), QStringLiteral("documents"));
    QVERIFY(directory.value(QStringLiteral("isDir")).toBool());
    QCOMPARE(directory.value(QStringLiteral("size")).toLongLong(), qint64(4096));

    const QVariantMap file = entries.at(1).toMap();
    QCOMPARE(file.value(QStringLiteral("name")).toString(), QStringLiteral("report final.txt"));
    QVERIFY(!file.value(QStringLiteral("isDir")).toBool());
    QCOMPARE(file.value(QStringLiteral("size")).toLongLong(), qint64(1536));
}

void FtpClientParserTest::parsesWindowsListing()
{
    const QByteArray input =
        "10-08-26  09:30AM       <DIR>          documents\r\n"
        "10-08-26  09:31AM                1280 report.pdf\r\n";
    const QVariantList entries = FtpClient::parseListEntries(input);
    QCOMPARE(entries.size(), 2);
    QCOMPARE(entries.at(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("documents"));
    QVERIFY(entries.at(0).toMap().value(QStringLiteral("isDir")).toBool());
    QCOMPARE(entries.at(1).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("report.pdf"));
    QVERIFY(!entries.at(1).toMap().value(QStringLiteral("isDir")).toBool());
    QCOMPARE(entries.at(1).toMap().value(QStringLiteral("size")).toLongLong(), qint64(1280));
}

void FtpClientParserTest::ignoresDotEntriesAndUnrecognizedLines()
{
    const QByteArray input =
        "drwxr-xr-x 2 owner group 4096 Oct 08 11:20 .\r\n"
        "drwxr-xr-x 2 owner group 4096 Oct 08 11:20 ..\r\n"
        "This line is not an FTP LIST entry\r\n"
        "-rw-r--r-- 1 owner group 5 Oct 08 11:20 ok.txt\r\n";
    const QVariantList entries = FtpClient::parseListEntries(input);
    QCOMPARE(entries.size(), 1);
    QCOMPARE(entries.first().toMap().value(QStringLiteral("name")).toString(), QStringLiteral("ok.txt"));
}

QTEST_GUILESS_MAIN(FtpClientParserTest)
#include "tst_ftpclient.moc"
