#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "heatmapwidget.h"
#include "pressuremodel.h"
#include "colormap_defs.h"

#include <QFrame>
#include <QVBoxLayout>
#include <QDebug>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    m_model   = new PressureModel(this);
    setupHeatmap();

    // 模型 → 热力图：每帧推送
    connect(m_model, &PressureModel::frameReady,
            m_heatmap, &HeatmapWidget::updateFrame);

    // ---- 初始状态：相关系数矩阵 + COP 不可勾 ----
    ui->cbMode->setCurrentIndex(0);        // 触发 on_cbMode_currentIndexChanged
    m_heatmap->setCopEnabled(false);
    applyCopUi(false);
    refreshBandText();

    m_model->setFrozen(false);
    m_model->start(50);                    // 20 Hz
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::setupHeatmap()
{
    m_heatmap = new HeatmapWidget(ui->frameHeatmap);
    m_heatmap->setMatrixSize(m_model->rows(), m_model->cols());
    m_heatmap->setValueRange(m_model->zMin(), m_model->zMax());
    m_heatmap->setRenderMode(HeatmapWidget::RenderMode::Cells);
    m_heatmap->setContourStep(0.05);

    // 塞进 .ui 里预留的 frameHeatmap 占位容器
    auto* vl = new QVBoxLayout(ui->frameHeatmap);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->addWidget(m_heatmap);
}

void MainWindow::refreshBandText()
{
    const double z0 = m_heatmap->zMin();
    const double z1 = m_heatmap->zMax();
    QString s = QString("当前值域 %1 ~ %2\n分界：\n")
                .arg(z0, 0, 'f', 2).arg(z1, 0, 'f', 2);
    static const char* kName[4] = { "绿", "黄", "橙", "红" };
    for (int i = 0; i < CM::bandCount(); ++i) {
        const auto rg = CM::bandRange(i, z0, z1);
        s += QString("  %1: %2 ~ %3\n")
             .arg(QString::fromUtf8(kName[i]))
             .arg(rg.first, 0, 'f', 3).arg(rg.second, 0, 'f', 3);
    }
    ui->lblBand->setText(s);
}

void MainWindow::applyCopUi(bool isPressure)
{
    ui->ckCop->setEnabled(isPressure);
    if (isPressure) {
        ui->ckCop->setToolTip(QString());
    } else {
        ui->ckCop->setChecked(false);      // 切回相关矩阵：强制取消并清空轨迹
        ui->ckCop->setToolTip("仅在「原始压力场 kPa」模式下可用");
        m_heatmap->clearCop();
    }
}

void MainWindow::syncCopFromModel()
{
    const bool isPressure = (m_model->mode() == PressureModel::Mode::Pressure);
    applyCopUi(isPressure);
    if (isPressure) ui->ckCop->setChecked(true);
}

/* ============================ 槽函数 ============================ */

void MainWindow::on_cbMode_currentIndexChanged(int index)
{
    if (!m_model || !m_heatmap) return;    // setupUi 期间尚未就绪
    const auto m = static_cast<PressureModel::Mode>(index);
    m_model->setMode(m);
    m_heatmap->setValueRange(m_model->zMin(), m_model->zMax());
    syncCopFromModel();
    refreshBandText();
    m_heatmap->replotNow();
}

void MainWindow::on_cbRender_currentIndexChanged(int index)
{
    if (!m_heatmap) return;
    m_heatmap->setRenderMode(static_cast<HeatmapWidget::RenderMode>(index));
}

void MainWindow::on_ckValues_toggled(bool on)
{
    if (m_heatmap) m_heatmap->setShowValues(on);
}

void MainWindow::on_ckCop_toggled(bool on)
{
    if (!m_heatmap || !m_model) return;
    // 只有压力场模式才真正开启；相关矩阵模式下即便信号进来也忽略
    m_heatmap->setCopEnabled(on && m_model->mode() == PressureModel::Mode::Pressure);
}

void MainWindow::on_ckFreeze_toggled(bool on)
{
    if (m_model) m_model->setFrozen(on);
    refreshBandText();
}

void MainWindow::on_btnPause_clicked()
{
    if (m_model) m_model->toggle();
}
