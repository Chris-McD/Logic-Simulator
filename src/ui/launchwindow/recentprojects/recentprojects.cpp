/****************************************************************************
 *
 * @file recentprojects.cpp
 * @author B. Landis
 * @date 2026-11-21
 *
 * @details
 * Implements the RecentProjects helpers. See recentprojects.h.
 *
 ****************************************************************************/
#include "recentprojects.h"

#include <QFileInfo>
#include <QSettings>

namespace
{
constexpr char kKey[] = "recentProjects";

void store(const QStringList &paths)
{
    QSettings().setValue(kKey, paths);
}

QString normalized(const QString &path)
{
    return QFileInfo(path).absoluteFilePath();
}
} // namespace

namespace RecentProjects {

QStringList list()
{
    return QSettings().value(kKey).toStringList();
}

void add(const QString &path)
{
    const QString p = normalized(path);
    QStringList paths = list();
    paths.removeAll(p);
    paths.prepend(p);
    while (paths.size() > kMaxEntries)
        paths.removeLast();
    store(paths);
}

void remove(const QString &path)
{
    QStringList paths = list();
    paths.removeAll(normalized(path));
    store(paths);
}

} // namespace RecentProjects
