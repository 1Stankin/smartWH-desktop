#pragma once

#include <QPixmap>
#include <QVariantAnimation>
#include <QWidget>

class ThemeTransition final : public QWidget
{
public:
    explicit ThemeTransition(QWidget *window);
    void toggleTheme();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void finish();

    QPixmap m_snapshot;
    QVariantAnimation m_fade;
};
