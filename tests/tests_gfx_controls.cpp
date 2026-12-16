#include <QApplication>
#include <QDialog>
#include <QMenu>
#include <QMenuBar>
#include <QTextBrowser>
#include <QTextDocument>
#include <QtGlobal>
#include <catch2/catch_test_macros.hpp>
#include "./tests_gfx_support.h"
#include "ui/mainwindow/mainwindow.h"

namespace
{
/****************************************************************************
 * @brief The menu bar menu whose visible title is @p title, or nullptr
 ****************************************************************************/
QMenu* menuWithTitle(const QMenuBar& bar, const QString& title)
{
    for (QAction* a : bar.actions())
    {
        if (auto* m = qobject_cast<QMenu*>(a->menu()))
        {
            QString t = m->title(); // may still carry the '&' mnemonic
            t.remove(QLatin1Char('&'));
            if (t == title)
                return m;
        }
    }
    return nullptr;
}
} // namespace

TEST_CASE("controls reference covers every implemented control")
{
    guiApp();
    const QString html = MainWindow::controlsReferenceHtml();

    const QStringList keys = {
        // canvas mouse and gestures
        "wheel",
        "middle",
        "drag",
        "switch",
        // library placement
        "double-click",
        "Enter",
        // context menus
        "Rename",
        "Properties",
        "Create Subcircuit",
        "Edit instance",
        "Edit definition",
        // subcircuit drill-down
        "breadcrumb",
        "Esc",
        // keyboard shortcuts
        "Ctrl+N",
        "Ctrl+O",
        "Ctrl+S",
        "Ctrl+Q",
        "Ctrl+Z",
        "Ctrl+Y",
        "Ctrl+A",
        "Ctrl+X",
        "Ctrl+C",
        "Ctrl+V",
        "Ctrl+E",
        "F5",
        "F10",
        "Ctrl+Shift+R",
        "Delete",
        "Backspace",
        "Alt+L",
        "Alt+Enter",
        "Fit",
        "Zoom",
        // arrow-key panning (inherited scroll-area behaviour)
        "← / → / ↑ / ↓",
        "Pan the view",
    };
    for (const QString& key : keys)
    {
        CAPTURE(key);
        REQUIRE(html.contains(key));
    }
}

TEST_CASE("Help menu Controls action opens a read-only scrollable dialog")
{
    guiApp();
    MainWindow win;

    QMenu* help = menuWithTitle(*win.menuBar(), QStringLiteral("Help"));
    REQUIRE(help != nullptr);

    QAction* controls_act = nullptr;
    for (QAction* a : help->actions())
        if (a->objectName() == QStringLiteral("helpControlsAction"))
            controls_act = a;
    REQUIRE(controls_act != nullptr);
    REQUIRE(controls_act->text() == QStringLiteral("&Controls"));

    // The existing Help entries must stay.
    bool has_about = false, has_about_qt = false;
    for (QAction* a : help->actions())
    {
        const QString text = a->text();
        has_about |= text == QStringLiteral("&About");
        has_about_qt |= text == QStringLiteral("About &Qt");
    }
    REQUIRE(has_about);
    REQUIRE(has_about_qt);

    // Triggering the action shows the reference dialog (non-modal, so the
    // test does not block); it must carry the same read-only reference.
    controls_act->trigger();
    auto* dlg = win.findChild<QDialog*>(QStringLiteral("controlsDialog"));
    REQUIRE(dlg != nullptr);
    REQUIRE(dlg->isVisible());

    auto* browser = dlg->findChild<QTextBrowser*>();
    REQUIRE(browser != nullptr);
    REQUIRE(browser->isReadOnly());

    // The dialog shows exactly the shared reference (toHtml() re-serialises
    // the document, so compare the rendered text instead).
    QTextDocument expected;
    expected.setHtml(MainWindow::controlsReferenceHtml());
    REQUIRE(browser->toPlainText() == expected.toPlainText());

    dlg->close();
}