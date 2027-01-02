// Copyright (C) Oleg Shparber, et al. <https://zealdocs.org>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "filemanager.h"

#include "application.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QThread>

#include <thread>

namespace Zeal::Core {

namespace {
Q_LOGGING_CATEGORY(log, "zeal.core.filemanager")

constexpr int RenameAttempts = 5;
constexpr unsigned long RenameRetryDelayMs = 100;

// Removes only the link if the path is one. QDir::removeRecursively() would delete the files behind it.
bool removeDirectory(const QString &path)
{
    const QFileInfo fileInfo(path);
    if (!fileInfo.isSymbolicLink() && !fileInfo.isJunction()) {
        return QDir(path).removeRecursively();
    }

#ifdef Q_OS_WIN
    return QDir().rmdir(path);
#else
    return QFile::remove(path);
#endif
}
} // namespace

FileManager::FileManager(QObject *parent)
    : QObject(parent)
{
    // Ensure that cache location exists.
    if (!QDir().mkpath(Application::cacheLocation())) {
        qCWarning(log, "Failed to create cache directory '%s'.", qPrintable(Application::cacheLocation()));
    }
}

bool FileManager::renameWithRetries(const QString &from, const QString &to)
{
    for (int attempt = 1;; ++attempt) {
        if (QDir().rename(from, to)) {
            return true;
        }

        if (attempt == RenameAttempts || !QFileInfo::exists(from) || QFileInfo::exists(to)) {
            return false;
        }

        QThread::msleep(RenameRetryDelayMs);
    }
}

bool FileManager::removeRecursively(const QString &path)
{
    qCDebug(log, "Removing '%s'...", qPrintable(path));

    if (!QFileInfo(path).isDir()) {
        qCWarning(log, "'%s' is not a directory.", qPrintable(path));
        return false;
    }

    const QString deletePath = QStringLiteral("%1.%2.deleteme")
                                   .arg(path, QString::number(QDateTime::currentMSecsSinceEpoch()));

    if (!renameWithRetries(path, deletePath)) {
        qCWarning(log, "Failed to rename '%s' to '%s'.", qPrintable(path), qPrintable(deletePath));
        return false;
    }

    qCDebug(log, "Renamed '%s' to '%s'.", qPrintable(path), qPrintable(deletePath));

    std::thread([deletePath]() {
        if (!removeDirectory(deletePath)) {
            qCWarning(log, "Failed to remove '%s'.", qPrintable(deletePath));
            return;
        }

        qCDebug(log, "Removed '%s'.", qPrintable(deletePath));
    }).detach();

    return true;
}

void FileManager::removePendingDeletions(const QString &path)
{
    if (path.isEmpty()) {
        qCWarning(log, "Cannot remove pending deletions without a storage path.");
        return;
    }

    std::thread([path]() {
        const QDir dir(path);
        const QStringList names = dir.entryList({QStringLiteral("*.deleteme")}, QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &name : names) {
            const QString deletePath = dir.filePath(name);
            if (!removeDirectory(deletePath)) {
                qCWarning(log, "Failed to remove '%s'.", qPrintable(deletePath));
                continue;
            }

            qCDebug(log, "Removed '%s'.", qPrintable(deletePath));
        }
    }).detach();
}

} // namespace Zeal::Core
