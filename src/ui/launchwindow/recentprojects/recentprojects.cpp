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
#include "ui/launchwindow/recentprojects/recentprojects.h"
#include <QFileInfo>
#include <QSettings>

namespace
{
constexpr char K_KEY[] = "recentProjects";

void store(const QStringList& paths)
{
    QSettings().setValue(K_KEY, paths);
}

QString normalized(const QString& path)
{
    return QFileInfo(path).absoluteFilePath();
}
} // namespace

namespace RecentProjects
{

QStringList list()
{
    return QSettings().value(K_KEY).toStringList();
}

void add(const QString& path)
{
    const QString p = normalized(path);
    QStringList paths = list();
    paths.removeAll(p);
    paths.prepend(p);
    while (paths.size() > K_MAX_ENTRIES)
        paths.removeLast();
    store(paths);
}

void remove(const QString& path)
{
    QStringList paths = list();
    paths.removeAll(normalized(path));
    store(paths);
}

} // namespace RecentProjects
