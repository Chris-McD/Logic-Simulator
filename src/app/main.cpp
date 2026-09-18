// File: main.cpp
#include <QtGui>
#include <QWidget>
#include <QApplication>
#include <iostream>


int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QWidget w;
    w.show();

    return app.exec();
}

