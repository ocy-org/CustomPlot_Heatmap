#pragma once
#include <QObject>
#include <QTimer>
#include <QVector>

class PressureModel : public QObject
{
    Q_OBJECT
public:
    enum class Mode { Correlation, Pressure };

    explicit PressureModel(QObject* parent = nullptr);

    int    rows() const { return m_rows; }
    int    cols() const { return m_cols; }
    Mode   mode() const { return m_mode; }
    double zMin() const { return m_zMin; }
    double zMax() const { return m_zMax; }

    void setMode(Mode m)  { m_mode = m; recompute(); }
    void setFrozen(bool f);
    bool isFrozen() const { return m_frozen; }
    bool isPaused() const { return m_paused; }

public slots:
    void start(int periodMs);
    void toggle() { m_paused = !m_paused; }
    void step();

signals:
    void frameReady(const QVector<double>& rowMajor);

private:
    struct Blob { double cy, cx, sy, sx, amp, vy, vx, phase; };

    void buildBlobs();
    void advance();
    void recompute();
    QVector<double> pressureField() const;
    void smoothInPlace(QVector<double>& v, int iters) const;

    int    m_rows = 8, m_cols = 8;
    Mode   m_mode = Mode::Correlation;
    double m_zMin = -0.42, m_zMax = 1.00;
    double m_noise = 0.06;
    double m_phase = 0.0;
    bool   m_paused = false;
    bool   m_frozen = false;
    QTimer m_timer;
    QVector<Blob> m_blobs;
    QVector<double> m_buf;
};
