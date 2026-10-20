// File: debugconsole.cpp
#include "debugconsole.h"
#include "../circuitscene/circuitscene.h"

#include <QCheckBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTime>
#include <QVBoxLayout>
#include <cstdio>

DebugConsole::DebugConsole(CircuitScene *scene, QWidget *parent)
    : QWidget(parent), scene_(scene)
{
    view_ = new QPlainTextEdit;
    view_->setReadOnly(true);
    view_->setMaximumBlockCount(5000);          // keep memory bounded
    view_->setLineWrapMode(QPlainTextEdit::NoWrap);
    view_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    showMoves_  = new QCheckBox(tr("Moves"));
    showStates_ = new QCheckBox(tr("States"));
    echoStdout_ = new QCheckBox(tr("Echo to console"));
    for (QCheckBox *b : {showMoves_, showStates_, echoStdout_})
        b->setChecked(true);

    auto *snapshot = new QPushButton(tr("Dump JSON"));
    snapshot->setToolTip(tr("Print the whole circuit as it would be saved"));
    connect(snapshot, &QPushButton::clicked, this, &DebugConsole::dumpSnapshot);
    auto *clear = new QPushButton(tr("Clear log"));
    connect(clear, &QPushButton::clicked, view_, &QPlainTextEdit::clear);

    auto *bar = new QHBoxLayout;
    bar->addWidget(showMoves_);
    bar->addWidget(showStates_);
    bar->addWidget(echoStdout_);
    bar->addStretch();
    bar->addWidget(snapshot);
    bar->addWidget(clear);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->addLayout(bar);
    layout->addWidget(view_);

    connect(scene_, &CircuitScene::logEvent, this, &DebugConsole::logEvent);
}

void DebugConsole::logEvent(const QString &type, const QJsonObject &data)
{
    ++seq_;     // counts every event, shown or not, so gaps reveal filtering
    if (type == QLatin1String("move_component") && !showMoves_->isChecked())
        return;
    if (type == QLatin1String("state") && !showStates_->isChecked())
        return;

    append(QStringLiteral("%1  #%2  %3 %4")
               .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")))
               .arg(seq_, 5, 10, QLatin1Char('0'))
               .arg(type, -16)
               .arg(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact))));
}

void DebugConsole::dumpSnapshot()
{
    append(QStringLiteral("---- snapshot ----\n")
           + QString::fromUtf8(QJsonDocument(scene_->toJson()).toJson(QJsonDocument::Indented))
                 .trimmed());
}

void DebugConsole::append(const QString &line)
{
    view_->appendPlainText(line);
    if (echoStdout_->isChecked()) {
        std::fputs(line.toUtf8().constData(), stdout);
        std::fputc('\n', stdout);
        std::fflush(stdout);
    }
}
