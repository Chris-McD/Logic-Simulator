// File: grid.cpp
#include "grid.h"

Grid::Grid(QWidget* parent)
    : QGraphicsView(parent)
{
    setWindowTitle(tr("Grid Test"));
    scene.addText("Hello, world!");
    QBrush brush(QColor::fromRgb(255,255,255));
    QPen pen(brush, 10);
    scene.addRect(0, 0, 200, 200, pen);
    setScene(&scene);
    rotate(0);
    scroll(200, 200);
}


/*void Grid::paintEvent(QPaintEvent *event) 
{
    QPainter painter(this);
    painter.setBackground(QBrush(QColor::fromRgb(0,0,0)));
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(0, 0, 500, 500, QColor::fromRgb(255, 255, 255));
    painter.setPen(Qt::NoPen);
}*/
