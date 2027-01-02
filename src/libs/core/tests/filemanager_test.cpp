// Copyright (C) Oleg Shparber, et al. <https://zealdocs.org>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../filemanager.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

using Zeal::Core::FileManager;

namespace {
bool createFile(const QString &path)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly);
}

bool createDirectoryLink(const QString &target, const QString &linkPath)
{
#ifdef Q_OS_WIN
    // Unlike a symbolic link, a junction needs no special privileges.
    QProcess process;
    process.setNativeArguments(QStringLiteral("/c mklink /J \"%1\" \"%2\"")
                                   .arg(QDir::toNativeSeparators(linkPath), QDir::toNativeSeparators(target)));
    process.start(QStringLiteral("cmd.exe"), {});
    return process.waitForFinished() && process.exitCode() == 0;
#else
    return QFile::link(target, linkPath);
#endif
}
} // namespace

class FileManagerTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void removeRecursively_directory();
    void removeRecursively_link();

    void removePendingDeletions_directory();
    void removePendingDeletions_link();

private:
    std::unique_ptr<QTemporaryDir> m_dir;
    QString m_storagePath;
    QString m_outsidePath;
    QString m_outsideFile;
};

void FileManagerTest::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    QVERIFY(m_dir->isValid());

    m_storagePath = m_dir->filePath(QStringLiteral("storage"));
    QVERIFY(QDir().mkpath(m_storagePath));

    m_outsidePath = m_dir->filePath(QStringLiteral("outside"));
    m_outsideFile = m_outsidePath + QStringLiteral("/Contents/Info.plist");
    QVERIFY(createFile(m_outsideFile));
}

void FileManagerTest::cleanup()
{
    m_dir.reset();
}

void FileManagerTest::removeRecursively_directory()
{
    const QString path = m_storagePath + QStringLiteral("/Test.docset");
    QVERIFY(createFile(path + QStringLiteral("/Contents/Info.plist")));

    QVERIFY(FileManager::removeRecursively(path));

    QVERIFY(!QFileInfo::exists(path));
    QTRY_VERIFY(QDir(m_storagePath).isEmpty());
}

void FileManagerTest::removeRecursively_link()
{
    const QString path = m_storagePath + QStringLiteral("/Test.docset");
    QVERIFY(createDirectoryLink(m_outsidePath, path));

    QVERIFY(FileManager::removeRecursively(path));

    QTRY_VERIFY(QDir(m_storagePath).isEmpty());
    QVERIFY(QFileInfo::exists(m_outsideFile));
}

void FileManagerTest::removePendingDeletions_directory()
{
    QVERIFY(createFile(m_storagePath + QStringLiteral("/Test.docset.deleteme/Contents/Info.plist")));
    QVERIFY(createFile(m_storagePath + QStringLiteral("/Other.docset/Contents/Info.plist")));

    FileManager::removePendingDeletions(m_storagePath);

    QTRY_COMPARE(QDir(m_storagePath).entryList(QDir::AllEntries | QDir::NoDotAndDotDot),
                 QStringList{QStringLiteral("Other.docset")});
}

void FileManagerTest::removePendingDeletions_link()
{
    QVERIFY(createDirectoryLink(m_outsidePath, m_storagePath + QStringLiteral("/Test.docset.deleteme")));

    FileManager::removePendingDeletions(m_storagePath);

    QTRY_VERIFY(QDir(m_storagePath).isEmpty());
    QVERIFY(QFileInfo::exists(m_outsideFile));
}

QTEST_GUILESS_MAIN(FileManagerTest)
#include "filemanager_test.moc"
