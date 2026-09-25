// File: grid.cpp
#include "grid.h"

Grid::Grid(QWidget* parent)
    : QWidget(parent)
{
    setWindowTitle(tr("Grid Test"));
    setFixedSize(800, 800);
}


void Grid::paintEvent(QPaintEvent *event) 
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(width() / 2, height() / 2);
    painter.fillRect(-25, -25, 50, 50, QColor::fromRgb(255, 255, 255));
    painter.setPen(Qt::NoPen);

}
