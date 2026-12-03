/****************************************************************************
 *
 * @file launchwindow.cpp
 * @author B. Landis
 * @date 2026-11-21
 *
 * @details
 * Implements the LaunchWindow class. See launchwindow.h.
 *
 ****************************************************************************/
#include "launchwindow.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include "ui/launchwindow/collabdialog/collabdialog.h"
#include "ui/mainwindow/mainwindow.h"
#include "ui/launchwindow/recentprojects/recentprojects.h"

namespace
{
QPushButton *makeButton(const QString &text, const QString &hint, QWidget *parent)
{
    auto *b = new QPushButton(text, parent);
    b->setToolTip(hint);
    b->setMinimumHeight(36);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}
} // namespace

LaunchWindow::LaunchWindow(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle(tr("LogiSim"));
    setAttribute(Qt::WA_DeleteOnClose);

    // ----- Left: title and actions -----------------------------------------
    auto *title = new QLabel(tr("LogiSim"));
    QFont titleFont = title->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 2.2);
    titleFont.setBold(true);
    title->setFont(titleFont);

    auto *subtitle = new QLabel(tr("Logic circuit simulator"));
    subtitle->setEnabled(false);   // dimmed secondary text

    auto *newButton = makeButton(tr("Create New Project"),
                                 tr("Start with an empty circuit"), this);
    auto *openButton = makeButton(tr("Open Project..."),
                                  tr("Open a saved circuit from disk"), this);
    auto *collabButton = makeButton(tr("Collaborate..."),
                                    tr("Host a shared session or join someone else's"), this);
    auto *demoButton = makeButton(tr("Open Demo Circuit"),
                                  tr("Explore a small starter circuit"), this);
    newButton->setDefault(true);

    connect(newButton, &QPushButton::clicked, this, &LaunchWindow::newProject);
    connect(openButton, &QPushButton::clicked, this, &LaunchWindow::openProject);
    connect(collabButton, &QPushButton::clicked, this, &LaunchWindow::collaborate);
    connect(demoButton, &QPushButton::clicked, this, &LaunchWindow::openDemo);

    auto *left = new QVBoxLayout;
    left->addWidget(title);
    left->addWidget(subtitle);
    left->addSpacing(24);
    left->addWidget(newButton);
    left->addWidget(openButton);
    left->addWidget(collabButton);
    left->addWidget(demoButton);
    left->addStretch();

    // ----- Right: recent projects ------------------------------------------
    auto *recentLabel = new QLabel(tr("Recent Projects"));
    QFont headingFont = recentLabel->font();
    headingFont.setBold(true);
    recentLabel->setFont(headingFont);

    recentList = new QListWidget;
    recentList->setAlternatingRowColors(true);
    recentList->setToolTip(tr("Double-click to open"));
    connect(recentList, &QListWidget::itemActivated, this, &LaunchWindow::openRecent);

    auto *right = new QVBoxLayout;
    right->addWidget(recentLabel);
    right->addWidget(recentList, 1);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(32, 32, 32, 32);
    layout->setSpacing(32);
    layout->addLayout(left, 2);
    layout->addLayout(right, 3);

    refreshRecent();
    resize(760, 440);
}

void LaunchWindow::refreshRecent()
{
    recentList->clear();
    for (const QString &path : RecentProjects::list())
    {
        const QFileInfo info(path);
        auto *item = new QListWidgetItem(
            QStringLiteral("%1\n%2").arg(info.completeBaseName(),
                                         QDir::toNativeSeparators(info.absolutePath())),
            recentList);
        item->setData(Qt::UserRole, path);
        item->setToolTip(QDir::toNativeSeparators(path));
    }

    if (recentList->count() == 0)
    {
        auto *empty = new QListWidgetItem(tr("No recent projects"), recentList);
        empty->setFlags(Qt::NoItemFlags);
    }
}

MainWindow *LaunchWindow::createMainWindow()
{
    auto *w = new MainWindow;
    w->setAttribute(Qt::WA_DeleteOnClose);
    w->setFixedSize(1200, 800);
    return w;
}

void LaunchWindow::finish(MainWindow *w)
{
    w->show();
    close();
}

void LaunchWindow::newProject()
{
    finish(createMainWindow());
}

void LaunchWindow::openProject()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open Project"), {}, tr("Logic circuit (*.json)"));
    if (!path.isEmpty())
        openPath(path);
}

void LaunchWindow::openRecent(QListWidgetItem *item)
{
    const QString path = item->data(Qt::UserRole).toString();
    if (path.isEmpty()) return;   // the "No recent projects" placeholder

    if (!QFileInfo::exists(path))
    {
        QMessageBox::warning(this, tr("Open Project"),
                             tr("%1 no longer exists. It has been removed from the list.")
                                 .arg(QDir::toNativeSeparators(path)));
        RecentProjects::remove(path);
        refreshRecent();
        return;
    }
    openPath(path);
}

bool LaunchWindow::openPath(const QString &path)
{
    MainWindow *w = createMainWindow();
    if (!w->openProject(path))
    {
        delete w;
        QMessageBox::warning(this, tr("Open Project"),
                             tr("Could not read %1").arg(QDir::toNativeSeparators(path)));
        return false;
    }
    finish(w);
    return true;
}

void LaunchWindow::collaborate()
{
    CollabDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    MainWindow *w = createMainWindow();
    if (!w->beginSession(dialog.sessionRole(), dialog.hostAddress(), dialog.port()))
    {
        delete w;   // beginSession already explained why
        return;
    }
    finish(w);
}

void LaunchWindow::openDemo()
{
    MainWindow *w = createMainWindow();
    w->loadDemo();
    finish(w);
}
