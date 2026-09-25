// File: grid.h
#pragma once

#include <QWidget>
#include <qpainter.h>
#include <qgraphicsscene.h>
#include <qgraphicsview.h>
#include <iostream>

class Grid : public QGraphicsView
{
    Q_OBJECT;
public:
    Grid(QWidget* parent = nullptr);
protected:
    //void paintEvent(QPaintEvent *event) override;
private:
    QGraphicsScene scene;
};
