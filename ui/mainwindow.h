#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "ElaWindow.h"

class ElaContentDialog;
class HomePage;
class QCloseEvent;

class MainWindow : public ElaWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void initWindow();
    void initNavigation();

    /// 配置退出确认框（文案 + 三个按钮的语义）。
    void initCloseDialog();

    ElaContentDialog *m_closeDialog{nullptr};
    HomePage* m_homePage{nullptr};
    /// “设置”导航页的 key（ElaWindow::navigation 用）。
    QString m_settingsPageKey;
    bool m_shuttingDown = false;
};

#endif // MAINWINDOW_H
