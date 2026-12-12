#pragma once

#include <QWidget>

class QLabel;

class LoadingScreen : public QWidget {
    Q_OBJECT
public:
    explicit LoadingScreen(QWidget* parent = nullptr);
    void setTitle(const QString& text);
    void setSubtitle(const QString& text);

private:
    QLabel* title_;
    QLabel* subtitle_;
};
