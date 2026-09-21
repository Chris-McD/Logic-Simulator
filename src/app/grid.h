// File: grid.h
#pragma once

#include <QWidget>


class Grid : public QWidget
{
    Q_OBJECT;
public:
    Grid(QWidget* parent = nullptr);
protected:
    void paintEvent(QPaintEvent *event) override;
private:
};
