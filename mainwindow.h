#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

class PressureModel;
class HeatmapWidget;

namespace Ui {
class MainWindow;
}

/*
 * 主窗口：只负责把 UI 控件与模型 / 热力图接起来。
 * 控件全部在 mainwindow.ui 里布局，这里只写逻辑。
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow();

private slots:
    // 由 .ui 里的控件自动连接（on_<objectName>_<signal> 命名约定）
    void on_cbMode_currentIndexChanged(int index);
    void on_cbRender_currentIndexChanged(int index);
    void on_ckValues_toggled(bool on);
    void on_ckCop_toggled(bool on);
    void on_ckFreeze_toggled(bool on);
    void on_btnPause_clicked();

private:
    void setupHeatmap();          // 创建热力图并塞进 .ui 预留的占位容器
    void refreshBandText();       // 刷新"当前值域 / 4 段分界"文字
    void applyCopUi(bool isPressure);   // 统一管 COP 复选框的可用性
    void syncCopFromModel();      // 按当前模式同步 ckCop 的勾选与可用态

    Ui::MainWindow* ui;
    PressureModel*  m_model   = nullptr;
    HeatmapWidget*  m_heatmap = nullptr;
};

#endif // MAINWINDOW_H
