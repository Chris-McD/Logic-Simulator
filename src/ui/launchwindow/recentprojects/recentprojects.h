/****************************************************************************
 *
 * @file recentprojects.h
 * @author B. Landis
 * @date 2026-11-21
 *
 * @details
 * Defines the RecentProjects helpers of the GUI.
 * Keeps a short, most-recent-first list of project files in QSettings so
 * the launch window can offer them again.
 *
 ****************************************************************************/
#pragma once

#include <QStringList>

/*****************************************************************************
 * @brief RecentProjects namespace, the persisted list of recent projects
 *****************************************************************************/
namespace RecentProjects
{

/*****************************************************************************
 * @brief Most entries kept in the list
 *****************************************************************************/
inline constexpr int K_MAX_ENTRIES = 10;

/*****************************************************************************
 * @brief The recent project paths, most recent first
 *****************************************************************************/
QStringList list();

/*****************************************************************************
 * @brief Moves a path to the front of the list (adding it if new)
 * @param[in] path Project file that was just opened or saved
 *****************************************************************************/
void add(const QString& path);

/*****************************************************************************
 * @brief Drops a path from the list, e.g. when the file no longer exists
 * @param[in] path Project file to forget
 *****************************************************************************/
void remove(const QString& path);

} // namespace RecentProjects
