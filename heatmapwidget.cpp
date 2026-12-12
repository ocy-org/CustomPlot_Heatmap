#include "heatmapwidget.h"
#include "colormap_defs.h"

#include <QVBoxLayout>
#include <QTimer>
#include <QPen>
#include <QBrush>
#include <QFont>
#include <cmath>
// ---------- 色条刻度：严格钉在 4 段分界上 ----------
class BandTicker : public QCPAxisTicker
{
protected:
    QVector<double> createTickVector(double tickStep, const QCPRange& range) override
    {
        Q_UNUSED(tickStep)
        QVector<double> t;
        const int n = CM::bandCount();
        for (int i = 0; i <= n; ++i) {
            const double v = m_z0 + (m_z1 - m_z0) * i / double(n);
            if (v >= range.lower && v <= range.upper) t << v;
        }
        return t;
    }
public:
    BandTicker(double z0, double z1) : m_z0(z0), m_z1(z1) {}
private:
    double m_z0, m_z1;
};
// ---------- 离散 4 色带（不依赖 colormap_defs 里的 QCP 类型） ----------
static QCPColorGradient makeBandedGradient(double zMin, double zMax)
{
    Q_UNUSED(zMin)
    Q_UNUSED(zMax)
    const QVector<QColor> pal = CM::palette();
    const int n = pal.size();
    QCPColorGradient g;
    g.clearColorStops();
    if (n == 0) return g;
    for (int i = 0; i < n; ++i) {
        const double tA = qBound(0.0, double(i) / double(n), 1.0);
        const double tB = qBound(0.0, double(i + 1) / double(n), 1.0);
        g.setColorStopAt(tA, pal.at(i));
        g.setColorStopAt(tB, pal.at(i));
    }
    g.setColorStopAt(1.0, pal.last());
    return g;
}

// ---------- 双线性上采样 ----------
static QVector<double> upsample(const QVector<double>& src, int rows, int cols, int step)
{
    if (step <= 1) return src;
    const int hr = (rows - 1) * step + 1;
    const int hc = (cols - 1) * step + 1;
    QVector<double> dst(hr * hc, 0.0);
    for (int r = 0; r < hr; ++r) {
        const double fr = double(r) / step;
        int r0 = int(fr);
        if (r0 > rows - 2) r0 = rows - 2;
        const double wr = fr - r0;
        for (int c = 0; c < hc; ++c) {
            const double fc = double(c) / step;
            int c0 = int(fc);
            if (c0 > cols - 2) c0 = cols - 2;
            const double wc = fc - c0;
            const double v00 = src[r0       * cols + c0];
            const double v01 = src[r0       * cols + c0 + 1];
            const double v10 = src[(r0 + 1) * cols + c0];
            const double v11 = src[(r0 + 1) * cols + c0 + 1];
            dst[r * hc + c] = v00 * (1.0 - wr) * (1.0 - wc) + v01 * (1.0 - wr) * wc
                            + v10 * wr * (1.0 - wc)         + v11 * wr * wc;
        }
    }
    return dst;
}

// ---------- 构造 / 析构 ----------
HeatmapWidget::HeatmapWidget(QWidget* parent) : QWidget(parent)
{
    setupBase();
}

HeatmapWidget::~HeatmapWidget()
{
    for (QCPItemText* t : m_labels) {
        if (t) { m_plot->removeItem(t); delete t; }
    }
    m_labels.clear();
    for (QCPCurve* c : m_contours) {
        if (c) { m_plot->removePlottable(c); delete c; }
    }
    m_contours.clear();
}

// ---------- 基础搭建 ----------
void HeatmapWidget::setupBase()
{
    m_plot = new QCustomPlot(this);
    m_plot->setBackground(QBrush(QColor(255, 255, 255)));

    auto* vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->addWidget(m_plot);

    m_colorScale = new QCPColorScale(m_plot);
    m_plot->plotLayout()->addElement(0, 1, m_colorScale);
    m_colorScale->setType(QCPAxis::atRight);
    m_colorScale->axis()->setLabel("值");

    QCPMarginGroup* mg = new QCPMarginGroup(m_plot);
    m_plot->axisRect()->setMarginGroup(QCP::msTop | QCP::msBottom, mg);
    m_colorScale->setMarginGroup(QCP::msTop | QCP::msBottom, mg);

    m_colorMap = new QCPColorMap(m_plot->xAxis, m_plot->yAxis);
    m_colorMap->setColorScale(m_colorScale);

    m_copGraph = m_plot->addGraph(m_plot->xAxis, m_plot->yAxis);
    m_copGraph->setPen(QPen(QColor(255, 255, 255), 2.2, Qt::DashLine));
    m_copGraph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCircle,
                                QColor(220, 30, 30), QColor(20, 20, 20), 8));
    m_copGraph->setName("COP");
    m_copGraph->setVisible(false);

    m_plot->xAxis->setLabel("列 col");
    m_plot->yAxis->setLabel("行 row");
    m_plot->xAxis->grid()->setVisible(false);
    m_plot->yAxis->grid()->setVisible(false);
    m_plot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
}

void HeatmapWidget::applyGradient()
{
    if (!m_colorMap || !m_colorScale) return;
    const QCPColorGradient g = makeBandedGradient(m_zMin, m_zMax);
    m_colorMap->setGradient(g);
    m_colorScale->setGradient(g);
}

// ---------- 尺寸（关键：修好纵横比与轴方向） ----------
void HeatmapWidget::setMatrixSize(int rows, int cols)
{
    m_rows = qMax(1, rows);
    m_cols = qMax(1, cols);
    m_buf.fill(0.0, m_rows * m_cols);
    m_copPts.clear();
    m_labelsBuilt = false;
    m_colorMap->data()->setSize(m_cols, m_rows);
    // ★ 端点 = 最外侧格子的格心（tight=false 语义），格心 0.5 ~ n-0.5
    m_colorMap->data()->setRange(QCPRange(0.5, double(m_cols) - 0.5),
                                 QCPRange(0.5, double(m_rows) - 0.5));
    m_plot->xAxis->setRange(0.0, double(m_cols));        // 轴仍是外边界 0~n
    m_plot->yAxis->setRange(0.0, double(m_rows));
    m_plot->yAxis->setRangeReversed(true);               // row0 在上
    refreshRaster();
}




void HeatmapWidget::setValueRange(double mn, double mx)
{
    m_zMin = mn;
    m_zMax = mx;
    applyGradient();
    m_colorScale->setDataRange(QCPRange(m_zMin, m_zMax));
    m_colorMap->setDataRange(QCPRange(m_zMin, m_zMax));

    // 色条刻度钉在 4 段分界上（与面板文字一致）
    QSharedPointer<BandTicker> tk(new BandTicker(m_zMin, m_zMax));
    m_colorScale->axis()->setTicker(tk);

    m_contourDirty = 1;
    replotNow();
}

void HeatmapWidget::setRenderMode(RenderMode m)
{
    m_mode = m;
    if (m == RenderMode::Cells) {
        m_colorMap->setInterpolate(false);
        m_colorMap->setTightBoundary(false);   // ★ 改
        m_colorMap->setAntialiased(false);
        for (QCPCurve* c : m_contours) if (c) c->setVisible(false);
    } else {
        m_colorMap->setInterpolate(true);
        m_colorMap->setTightBoundary(false);   // ★ 改
        m_colorMap->setAntialiased(true);
        m_contourDirty = 6;
    }
    refreshRaster();
    drawValueLabels();
    replotNow();
    qDebug() << "QCP version:" << QCUSTOMPLOT_VERSION
             << "tight:" << m_colorMap->tightBoundary();

}


void HeatmapWidget::setContourStep(double s)
{
    m_contourStep = s;
    m_contourDirty = 1;
    replotNow();
}

// ---------- 栅格数据 ----------
void HeatmapWidget::refreshRaster()
{
    if (!m_colorMap) return;

    if (m_mode == RenderMode::Cells) {
        // ================= Cells：完全保持原样，一个字不改 =================
        const QCPRange xRange(0.5, double(m_cols) - 0.5);
        const QCPRange yRange(0.5, double(m_rows) - 0.5);
        m_colorMap->data()->setSize(m_cols, m_rows);
        m_colorMap->data()->setRange(xRange, yRange);
        for (int r = 0; r < m_rows; ++r)
            for (int c = 0; c < m_cols; ++c)
                m_colorMap->data()->setCell(c, r, m_buf[r * m_cols + c]);
    } else {
        // ================= Smooth：仅这里改 =================
        const int hc = (m_cols - 1) * m_upStep + 1;
        const int hr = (m_rows - 1) * m_upStep + 1;
        m_hi = upsample(m_buf, m_rows, m_cols, m_upStep);
        m_colorMap->data()->setSize(hc, hr);
        // ★ 云图专用：range = 外边界(0, n) + tight=true
        //   → 上采样图像严格铺满 0~n，与矩阵图的 0~8 完全对齐
        m_colorMap->data()->setRange(QCPRange(0.0, double(m_cols)),
                                     QCPRange(0.0, double(m_rows)));
        m_colorMap->setTightBoundary(true);   // 只影响 Smooth（切回 Cells 会被下面恢复）
        for (int r = 0; r < hr; ++r)
            for (int c = 0; c < hc; ++c)
                m_colorMap->data()->setCell(c, r, m_hi[r * hc + c]);
    }
}





// ---------- 保持 1:1 方格 ----------
void HeatmapWidget::fixAspect()
{
    if (!m_plot || !m_plot->axisRect()) return;
    const QRect rc = m_plot->axisRect()->rect();
    if (rc.width() < 20 || rc.height() < 20) return;

    const double xSpan = double(m_cols);
    const double ySpan = double(m_rows);
    const double want  = xSpan / ySpan;                 // 方阵 = 1.0
    const double have  = double(rc.width()) / double(rc.height());
    if (qAbs(have - want) < 0.02) return;

    const double xc = m_plot->xAxis->range().center();
    const double yc = m_plot->yAxis->range().center();

    if (have > want) {
        // 画区偏宽 → 以中心为基准，把 x 跨度缩到与 y 匹配
        const double half = ySpan * have / want / 2.0;
        m_plot->xAxis->setRange(xc - half, xc + half);
        m_plot->yAxis->setRange(yc + ySpan / 2.0, yc - ySpan / 2.0);
    } else {
        // 画区偏高 → 以中心为基准，把 y 跨度缩到与 x 匹配
        const double half = xSpan * want / have / 2.0;
        m_plot->xAxis->setRange(xc - xSpan / 2.0, xc + xSpan / 2.0);
        m_plot->yAxis->setRange(yc + half, yc - half);
    }
}

void HeatmapWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    fixAspect();
}

// ---------- 每帧 ----------
void HeatmapWidget::updateFrame(const QVector<double>& rowMajor)
{
    if (rowMajor.size() != m_rows * m_cols) return;
    m_buf = rowMajor;
    refreshRaster();

    if (m_copEnabled && m_showCop) {
        double sw = 0.0, sx = 0.0, sy = 0.0;
        for (int r = 0; r < m_rows; ++r) {
            for (int c = 0; c < m_cols; ++c) {
                const double v = m_buf[r * m_cols + c];
                if (v <= 0.0) continue;
                sw += v;
                sx += v * (double(c) + 0.5);
                sy += v * (double(r) + 0.5);
            }
        }
        if (sw > 1e-6) {
            appendCop(QPointF(sx / sw, sy / sw));
            m_copGraph->setVisible(true);
        }
    } else if (!m_copPts.isEmpty()) {
        clearCop();
    }

    if (m_mode == RenderMode::Cells) drawValueLabels();

    if (m_mode == RenderMode::Smooth && m_contourDirty > 0) {
        if (--m_contourDirty == 0) rebuildContours();
    }

    if (!m_pendingReplot) {
        m_pendingReplot = true;
        QTimer::singleShot(0, this, [this]() {
            m_pendingReplot = false;
            if (m_plot) m_plot->replot(QCustomPlot::rpQueuedReplot);
        });
    }
}

// ---------- 格内数值：只建一次，每帧改文字 ----------
void HeatmapWidget::drawValueLabels()
{
    if (!m_showValues || m_mode != RenderMode::Cells) {
        for (QCPItemText* t : m_labels) if (t) t->setVisible(false);
        return;
    }

    if (!m_labelsBuilt || m_labels.size() != m_rows * m_cols) {
        for (QCPItemText* t : m_labels) {
            if (t) { m_plot->removeItem(t); delete t; }
        }
        m_labels.clear();

        for (int r = 0; r < m_rows; ++r) {
            for (int c = 0; c < m_cols; ++c) {
                auto* t = new QCPItemText(m_plot);
                t->position->setAxes(m_plot->xAxis, m_plot->yAxis);
                t->position->setType(QCPItemPosition::ptPlotCoords);
                t->position->setCoords(double(c) + 0.5, double(r) + 0.5);
                t->setPositionAlignment(Qt::AlignCenter);
                t->setTextAlignment(Qt::AlignCenter);
                t->setFont(QFont(m_plot->font().family(), 8, QFont::Bold));
                t->setPen(QPen(Qt::NoPen));
                t->setBrush(QBrush(Qt::NoBrush));
                t->setClipToAxisRect(true);
                m_labels.append(t);
            }
        }
        m_labelsBuilt = true;
    }

    for (int r = 0; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            const int idx = r * m_cols + c;
            if (idx >= m_labels.size()) break;
            const double v = m_buf[idx];
            const int band = CM::indexOf(v, m_zMin, m_zMax);
            m_labels.at(idx)->setColor(
                (band >= 2) ? QColor(255, 255, 255) : QColor(20, 20, 20));
            m_labels.at(idx)->setText(QString::number(v, 'f', 3));
            m_labels.at(idx)->setVisible(true);
        }
    }
}

void HeatmapWidget::setShowValues(bool on)
{
    m_showValues = on;
    drawValueLabels();
    replotNow();
}

// ---------- 等值线：默认关闭（性能 + 避免竖条纹） ----------
void HeatmapWidget::rebuildContours()
{
    for (QCPCurve* c : m_contours) {
        if (c) { m_plot->removePlottable(c); delete c; }
    }
    m_contours.clear();

#if 0   // 需要等值线时把 0 改成 1
    if (m_mode != RenderMode::Smooth) return;
    if (m_zMax <= m_zMin || m_contourStep <= 1e-6) return;
    if (!m_colorMap || m_colorMap->data()->isEmpty()) return;

    const QPen cp(QColor(255, 255, 255, 90), 0.6, Qt::SolidLine);
    const int n = CM::bandCount();
    for (int b = 1; b < n; ++b) {
        const double lv = m_zMin + (m_zMax - m_zMin) * b / double(n);
        if (lv <= m_zMin || lv >= m_zMax) continue;

        auto* curve = new QCPCurve(m_plot->xAxis, m_plot->yAxis);
        curve->setPen(cp);
        curve->setScatterStyle(QCPScatterStyle::ssNone);
        curve->setLineStyle(QCPCurve::lsLine);

        QVector<double> xs, ys;
        const int cn = m_colorMap->data()->keySize();
        const int rn = m_colorMap->data()->valueSize();
        const QCPRange kr = m_colorMap->data()->keyRange();
        const QCPRange vr = m_colorMap->data()->valueRange();
        for (int j = 0; j < cn; j += 3) {
            for (int i = 0; i < rn - 1; ++i) {
                const double z0 = m_colorMap->data()->cell(j, i);
                const double z1 = m_colorMap->data()->cell(j, i + 1);
                if (z0 == z1) continue;
                if ((z0 - lv) * (z1 - lv) > 0.0) continue;
                const double t = (lv - z0) / (z1 - z0);
                xs << kr.lower + kr.size() * j / qMax(1, cn - 1);
                ys << vr.lower + vr.size() * (i + t) / qMax(1, rn - 1);
            }
        }
        if (xs.size() >= 2) curve->setData(xs, ys);
        m_contours.append(curve);
    }
#endif
}

// ---------- COP ----------
void HeatmapWidget::setCopEnabled(bool on)
{
    m_copEnabled = on;
    m_showCop    = on;
    if (!on) clearCop();
}

void HeatmapWidget::clearCop()
{
    m_copPts.clear();
    if (m_copGraph) {
        m_copGraph->setData(QVector<double>(), QVector<double>());
        m_copGraph->setVisible(false);
    }
}

void HeatmapWidget::appendCop(const QPointF& p)
{
    m_copPts.append(p);
    if (m_copPts.size() > 96) m_copPts.removeFirst();
    pushCopSamples();
}

void HeatmapWidget::pushCopSamples()
{
    if (!m_copGraph) return;
    QVector<double> xs, ys;
    xs.reserve(m_copPts.size());
    ys.reserve(m_copPts.size());
    for (const auto& p : m_copPts) { xs << p.x(); ys << p.y(); }
    m_copGraph->setData(xs, ys);
}

void HeatmapWidget::invalidateCache()
{
    replotNow();
}

void HeatmapWidget::replotNow()
{
    if (m_plot) m_plot->replot(QCustomPlot::rpQueuedReplot);
}
