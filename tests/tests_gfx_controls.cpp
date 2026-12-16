#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QFileDialog>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPointF>
#include <QStatusBar>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTimer>
#include <QtGlobal>
#include <catch2/catch_test_macros.hpp>
#include "./tests_gfx_support.h"
#include "ui/circuitscene/circuitscene.h"
#include "ui/circuitview/circuitview.h"
#include "ui/mainwindow/mainwindow.h"
#include "ui/qtwrappers/qtwrappers.h"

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

/****************************************************************************
 * @brief The action of @p win whose visible title is @p text, or nullptr
 ****************************************************************************/
QAction* actionWithText(const MainWindow& win, const QString& text)
{
    for (QAction* a : win.findChildren<QAction*>())
        if (a->text() == text)
            return a;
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

TEST_CASE("Open action is wired to Ctrl+O and triggers the open path")
{
    guiApp();
    MainWindow win;

    // QA C1/E7: the File menu shows "Open... Ctrl+O" — the shortcut really
    // belongs to this action, not to some other one.
    QMenu* file = menuWithTitle(*win.menuBar(), QStringLiteral("File"));
    REQUIRE(file != nullptr);
    QAction* open_act = nullptr;
    for (QAction* a : file->actions())
        if (a->text() == QStringLiteral("&Open..."))
            open_act = a;
    REQUIRE(open_act != nullptr);
    CHECK(open_act->isEnabled());
    CHECK(open_act->shortcuts().contains(QKeySequence(QKeySequence::Open)));

    // Triggering the action runs the open path: the modal file dialog shows
    // up. It is closed from inside its own event loop so the test does not
    // block.
    QFileDialog* opened = nullptr;
    QTimer::singleShot(0, [&opened] {
        if (auto* w = QApplication::activeModalWidget())
        {
            opened = qobject_cast<QFileDialog*>(w);
            w->close();
        }
    });
    open_act->trigger();
    REQUIRE(opened != nullptr);
    // NOTE: a headless key event cannot assert the shortcut path — QTest key
    // events do not reach QAction shortcut handling on the offscreen
    // platform. The live key path was verified on Xvfb instead (see the
    // task's progress log).
}

TEST_CASE("About text is app-specific")
{
    guiApp();
    // QA E3: the About box carries the app's own description, not the Qt
    // "Menu example" boilerplate.
    const QString text = MainWindow::aboutText();
    CHECK(text.contains(QStringLiteral("LogiSim")));
    CHECK_FALSE(
        text.contains(QStringLiteral("Menu example"), Qt::CaseInsensitive));

    // The About action shows exactly that text; the modal box is closed
    // from inside its own event loop so the test does not block.
    MainWindow win;
    QMenu* help = menuWithTitle(*win.menuBar(), QStringLiteral("Help"));
    REQUIRE(help != nullptr);
    QAction* about_act = nullptr;
    for (QAction* a : help->actions())
        if (a->text() == QStringLiteral("&About"))
            about_act = a;
    REQUIRE(about_act != nullptr);

    QString shown;
    QTimer::singleShot(0, [&shown] {
        if (auto* box =
                qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
        {
            shown = box->text();
            box->close();
        }
    });
    about_act->trigger();
    CHECK(shown == text);
}

TEST_CASE("wire-only copy shows status hint and clears clipboard")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* scene = view->currentScene();
    REQUIRE(scene != nullptr);

    QtSwitch* sw = new QtSwitch("S");
    QtLed* led = new QtLed("L");
    scene->addComponent(sw, QPointF(0, 0));
    scene->addComponent(led, QPointF(200, 0));
    scene->connectPins(sw->outputPin(0), led->inputPin(0));

    QAction* copy_act = actionWithText(win, QStringLiteral("&Copy"));
    QAction* paste_act = actionWithText(win, QStringLiteral("&Paste"));
    REQUIRE(copy_act != nullptr);
    REQUIRE(paste_act != nullptr);

    // Seed the clipboard through a component copy so a stale paste is
    // detectable below.
    scene->clearSelection();
    sw->setSelected(true);
    REQUIRE(copy_act->isEnabled());
    copy_act->trigger();
    REQUIRE(CircuitScene::canPaste());

    // D1=c: a wire-only selection keeps today's clipboard-clear behaviour...
    scene->clearSelection();
    QtWire* wire = sw->outputPin(0)->wires().first();
    wire->setSelected(true);
    copy_act->trigger();
    const auto before = scene->components().size();
    paste_act->trigger();
    CHECK(scene->components().size() == before);

    // ...but the status bar says why nothing was copied, so the action does
    // not look broken.
    CHECK(win.statusBar()->currentMessage().contains(
        QStringLiteral("No components to copy")));
    CHECK_FALSE(CircuitScene::canPaste());
}

TEST_CASE("component copy shows no hint")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* scene = view->currentScene();
    REQUIRE(scene != nullptr);

    QtSwitch* sw = new QtSwitch("S");
    scene->addComponent(sw, QPointF(0, 0));

    QAction* copy_act = actionWithText(win, QStringLiteral("&Copy"));
    QAction* paste_act = actionWithText(win, QStringLiteral("&Paste"));
    REQUIRE(copy_act != nullptr);
    REQUIRE(paste_act != nullptr);

    scene->clearSelection();
    sw->setSelected(true);
    copy_act->trigger();

    // AC2: a component copy behaves exactly as before — no hint appears and
    // the clipboard is filled (the paste really pastes the switch).
    CHECK_FALSE(win.statusBar()->currentMessage().contains(
        QStringLiteral("No components to copy")));
    CHECK(CircuitScene::canPaste());
    const auto before = scene->components().size();
    paste_act->trigger();
    CHECK(scene->components().size() == before + 1);
}
