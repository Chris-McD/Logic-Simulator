// File: debugconsole.h
#pragma once
#include <QJsonObject>
#include <QWidget>

class CircuitScene;
class QCheckBox;
class QPlainTextEdit;

// Live event log for debugging. Shows every message CircuitScene reports,
// one per line as "time  #seq  type  {compact json}", and mirrors each
// line to stdout so it also appears in the console window.
class DebugConsole : public QWidget
{
    Q_OBJECT
public:
    explicit DebugConsole(CircuitScene *scene, QWidget *parent = nullptr);

public slots:
    void logEvent(const QString &type, const QJsonObject &data);
    void dumpSnapshot();

private:
    void append(const QString &line);

    CircuitScene *scene_;
    QPlainTextEdit *view_;
    QCheckBox *showMoves_;
    QCheckBox *showStates_;
    QCheckBox *echoStdout_;
    quint64 seq_ = 0;
};
