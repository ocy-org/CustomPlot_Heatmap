#pragma once
#include <QWidget>
#include <QVector>
#include <QPointF>
#include "qcustomplot.h"

class HeatmapWidget : public QWidget
{
    Q_OBJECT
public:
    enum class RenderMode { Cells, Smooth };

    explicit HeatmapWidget(QWidget* parent = nullptr);
    ~HeatmapWidget() override;

    void setMatrixSize(int rows, int cols);
    void setValueRange(double minV, double maxV);
    void setRenderMode(RenderMode m);
    void setContourStep(double s);
    void setShowValues(bool on);
    void setShowCop(bool on)    { m_showCop = on; }
    void setCopEnabled(bool on);
    void clearCop();
    void replotNow();
    void invalidateCache();

    double zMin() const { return m_zMin; }
    double zMax() const { return m_zMax; }
    RenderMode renderMode() const { return m_mode; }
    bool copEnabled() const { return m_copEnabled; }

public slots:
    void updateFrame(const QVector<double>& rowMajor);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void setupBase();
    void applyGradient();
    void refreshRaster();
    void drawValueLabels();
    void rebuildContours();
    void appendCop(const QPointF& p);
    void pushCopSamples();
    void fixAspect();

    int    m_rows = 8, m_cols = 8;
    int    m_upStep = 12;
    double m_zMin = -0.42, m_zMax = 1.00;
    double m_contourStep = 0.05;
    bool   m_showValues = true;
    bool   m_showCop    = false;
    bool   m_copEnabled = false;
    bool   m_labelsBuilt = false;
    bool   m_pendingReplot = false;
    int    m_contourDirty = 0;
    RenderMode m_mode = RenderMode::Cells;

    QVector<double> m_buf, m_hi;
    QVector<QPointF> m_copPts;

    QCustomPlot*      m_plot       = nullptr;
    QCPColorMap*      m_colorMap   = nullptr;
    QCPColorScale*    m_colorScale = nullptr;
    QCPGraph*         m_copGraph   = nullptr;
    QVector<QCPItemText*> m_labels;
    QVector<QCPCurve*>    m_contours;
};
