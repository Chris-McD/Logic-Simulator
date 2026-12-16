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
#include "ui/launchwindow/launchwindow.h"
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
#include "ui/launchwindow/recentprojects/recentprojects.h"
#include "ui/mainwindow/mainwindow.h"

namespace
{
// text is the label, hint the tooltip
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QPushButton* makeButton(const QString& text, const QString& hint,
                        QWidget* parent)
{
    auto* b = new QPushButton(text, parent);
    b->setToolTip(hint);
    b->setMinimumHeight(36);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}
} // namespace

LaunchWindow::LaunchWindow(QWidget* parent)
    : QWidget(parent)
{
    setWindowTitle(tr("LogiSim"));
    setAttribute(Qt::WA_DeleteOnClose);

    // ----- Left: title and actions -----------------------------------------
    auto* title = new QLabel(tr("LogiSim"));
    QFont title_font = title->font();
    title_font.setPointSizeF(title_font.pointSizeF() * 2.2);
    title_font.setBold(true);
    title->setFont(title_font);

    auto* subtitle = new QLabel(tr("Logic circuit simulator"));
    subtitle->setEnabled(false); // dimmed secondary text

    auto* new_button = makeButton(tr("Create New Project"),
                                  tr("Start with an empty circuit"), this);
    auto* open_button = makeButton(tr("Open Project..."),
                                   tr("Open a saved circuit from disk"), this);
    auto* collab_button =
        makeButton(tr("Collaborate..."),
                   tr("Host a shared session or join someone else's"), this);
    auto* demo_button = makeButton(tr("Open Demo Circuit"),
                                   tr("Explore a small starter circuit"), this);
    new_button->setDefault(true);

    connect(new_button, &QPushButton::clicked, this, &LaunchWindow::newProject);
    connect(open_button, &QPushButton::clicked, this,
            &LaunchWindow::openProject);
    connect(collab_button, &QPushButton::clicked, this,
            &LaunchWindow::collaborate);
    connect(demo_button, &QPushButton::clicked, this, &LaunchWindow::openDemo);

    auto* left = new QVBoxLayout;
    left->addWidget(title);
    left->addWidget(subtitle);
    left->addSpacing(24);
    left->addWidget(new_button);
    left->addWidget(open_button);
    left->addWidget(collab_button);
    left->addWidget(demo_button);
    left->addStretch();

    // ----- Right: recent projects ------------------------------------------
    auto* recent_label = new QLabel(tr("Recent Projects"));
    QFont heading_font = recent_label->font();
    heading_font.setBold(true);
    recent_label->setFont(heading_font);

    recent_list_ = new QListWidget;
    recent_list_->setAlternatingRowColors(true);
    recent_list_->setToolTip(tr("Double-click to open"));
    connect(recent_list_, &QListWidget::itemActivated, this,
            &LaunchWindow::openRecent);

    auto* right = new QVBoxLayout;
    right->addWidget(recent_label);
    right->addWidget(recent_list_, 1);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(32, 32, 32, 32);
    layout->setSpacing(32);
    layout->addLayout(left, 2);
    layout->addLayout(right, 3);

    refreshRecent();
    resize(760, 440);
}

void LaunchWindow::refreshRecent()
{
    recent_list_->clear();
    for (const QString& path : RecentProjects::list())
    {
        const QFileInfo info(path);
        auto* item = new QListWidgetItem(
            QStringLiteral("%1\n%2").arg(
                info.completeBaseName(),
                QDir::toNativeSeparators(info.absolutePath())),
            recent_list_);
        item->setData(Qt::UserRole, path);
        item->setToolTip(QDir::toNativeSeparators(path));
    }

    if (recent_list_->count() == 0)
    {
        auto* empty =
            new QListWidgetItem(tr("No recent projects"), recent_list_);
        empty->setFlags(Qt::NoItemFlags);
    }
}

MainWindow* LaunchWindow::createMainWindow()
{
    auto* w = new MainWindow;
    w->setAttribute(Qt::WA_DeleteOnClose);
    return w;
}

void LaunchWindow::finish(MainWindow* w)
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

void LaunchWindow::openRecent(QListWidgetItem* item)
{
    const QString path = item->data(Qt::UserRole).toString();
    if (path.isEmpty())
        return; // the "No recent projects" placeholder

    if (!QFileInfo::exists(path))
    {
        QMessageBox::warning(
            this, tr("Open Project"),
            tr("%1 no longer exists. It has been removed from the list.")
                .arg(QDir::toNativeSeparators(path)));
        RecentProjects::remove(path);
        refreshRecent();
        return;
    }
    openPath(path);
}

bool LaunchWindow::openPath(const QString& path)
{
    MainWindow* w = createMainWindow();
    if (!w->openProject(path))
    {
        delete w;
        QMessageBox::warning(
            this, tr("Open Project"),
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

    MainWindow* w = createMainWindow();
    if (!w->beginSession(dialog.sessionRole(), dialog.hostAddress(),
                         dialog.port()))
    {
        delete w; // beginSession already explained why
        return;
    }
    finish(w);
}

void LaunchWindow::openDemo()
{
    MainWindow* w = createMainWindow();
    w->loadDemo();
    finish(w);
}
