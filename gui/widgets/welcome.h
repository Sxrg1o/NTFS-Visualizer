#pragma once

#include <QWidget>

class QFrame;

class WelcomeScreen : public QWidget {
    Q_OBJECT
public:
    explicit WelcomeScreen(QWidget* parent = nullptr);

signals:
    void imageSelected(const QString& path);

public slots:
    void openFileDialog();

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void setDragging(bool dragging);
    QFrame* drop_zone_;
};
