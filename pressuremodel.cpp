#include "pressuremodel.h"
#include "colormap_defs.h"
#include <QtMath>

/*
 * 数据生成原则：
 *  1. 空间连续：8 个二维高斯压力斑叠加，压力天然成团；
 *  2. 时间连续：斑心/幅度由相位驱动，帧间无跳变；
 *  3. 值域贴合 PM::kCorrMin/Max，使 4 个色档都有格子落入。
 */

void PressureModel::buildBlobs()
{
    static const struct { double cy,cx,sy,sx,amp,vy,vx,ph; } kSeed[8] = {
            { 1.6, 5.6, 0.85, 0.75, 20.0,  0.55, -0.45, 0.0 },
            { 1.7, 2.6, 0.80, 0.70, 22.0,  0.50,  0.42, 0.6 },
            { 3.9, 4.0, 1.05, 0.95,  4.0,  0.20,  0.00, 1.2 },
            { 5.8, 1.5, 0.75, 0.60, 25.0, -0.45,  0.50, 1.8 },
            { 6.0, 2.7, 0.70, 0.58, 27.0, -0.52,  0.22, 2.4 },
            { 6.0, 4.0, 0.72, 0.60, 24.0, -0.50, -0.20, 3.0 },
            { 5.8, 5.2, 0.80, 0.68, 18.0, -0.42, -0.50, 3.6 },
            { 5.5, 6.3, 0.90, 0.78, 12.0, -0.35, -0.48, 4.2 },
        };
    m_blobs.resize(8);
    for (int i = 0; i < 8; ++i) {
        m_blobs[i].cy    = kSeed[i].cy;   m_blobs[i].cx = kSeed[i].cx;
        m_blobs[i].sy    = kSeed[i].sy;   m_blobs[i].sx = kSeed[i].sx;
        m_blobs[i].amp   = kSeed[i].amp;
        m_blobs[i].vy    = kSeed[i].vy;   m_blobs[i].vx = kSeed[i].vx;
        m_blobs[i].phase = kSeed[i].ph;
    }
    m_buf.fill(0.0, m_rows * m_cols);
}

PressureModel::PressureModel(QObject* parent) : QObject(parent)
{
    buildBlobs();
    connect(&m_timer, &QTimer::timeout, this, &PressureModel::step);
    recompute();
}

void PressureModel::start(int periodMs) { m_timer.start(periodMs); }

void PressureModel::setFrozen(bool f)
{
    m_frozen = f;
    if (f) m_paused = false;      // 冻结帧时不允许暂停把它彻底卡死
    if (!m_paused) recompute();   // 立刻刷新一帧，界面不"僵住"
}

void PressureModel::advance()
{
    if (m_frozen) return;      // 冻结：相位不走，但仍会 recompute + 发帧
    m_phase += 0.22;
}

void PressureModel::step()
{
    if (m_paused) return;
    advance();
    recompute();
}

QVector<double> PressureModel::pressureField() const
{
    QVector<double> f(m_rows * m_cols, 0.0);
    for (int r = 0; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            double sum = 0.0;
            for (const auto& b : m_blobs) {
                const double cy = b.cy + b.vy * qSin(m_phase + b.phase);
                const double cx = b.cx + b.vx * qCos(m_phase * 0.9 + b.phase);
                const double a  = b.amp * (0.60 + 0.40 * qSin(m_phase * 1.7 + b.phase));
                const double dy = (r + 0.5) - cy;
                const double dx = (c + 0.5) - cx;
                sum += a * qExp(-(dy*dy / (2.0*b.sy*b.sy) + dx*dx / (2.0*b.sx*b.sx)));
            }
            f[r * m_cols + c] = qMax(0.0, sum);
        }
    }
    return f;
}

void PressureModel::smoothInPlace(QVector<double>& v, int iters) const
{
    for (int it = 0; it < iters; ++it) {
        QVector<double> t = v;
        for (int r = 0; r < m_rows; ++r) {
            for (int c = 0; c < m_cols; ++c) {
                double acc = 0.0; int n = 0;
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int dc = -1; dc <= 1; ++dc) {
                        const int rr = r + dr, cc = c + dc;
                        if (rr < 0 || rr >= m_rows || cc < 0 || cc >= m_cols) continue;
                        acc += t[rr * m_cols + cc]; ++n;
                    }
                }
                v[r * m_cols + c] = acc / qMax(1, n);
            }
        }
    }
}

void PressureModel::recompute()
{
    if (m_mode == Mode::Pressure) {
        QVector<double> f = pressureField();
        smoothInPlace(f, 2);
        m_buf = f;
        m_zMin = PM::kPresMin;  m_zMax = PM::kPresMax;   // 0 / 30
        emit frameReady(m_buf);
        return;
    }

    // ---- 相关系数矩阵：8 通道 = 8 个压力斑各自的空间贡献序列 ----
    const int K = m_blobs.size();
    QVector<QVector<double>> ch(K, QVector<double>(m_rows * m_cols, 0.0));
    for (int r = 0; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            for (int k = 0; k < K; ++k) {
                const Blob& b = m_blobs[k];
                const double cy = b.cy + b.vy * qSin(m_phase + b.phase);
                const double cx = b.cx + b.vx * qCos(m_phase * 0.9 + b.phase);
                const double a  = b.amp * (0.60 + 0.40 * qSin(m_phase * 1.7 + b.phase));
                const double dy = (r + 0.5) - cy, dx = (c + 0.5) - cx;
                ch[k][r * m_cols + c] =
                    a * qExp(-(dy*dy/(2*b.sy*b.sy) + dx*dx/(2*b.sx*b.sx)));
            }
        }
    }
    for (int k = 0; k < K; ++k) smoothInPlace(ch[k], 2);

    QVector<double> mean(K, 0.0);
    for (int k = 0; k < K; ++k) {
        double s = 0.0;
        for (double v : ch[k]) s += v;
        mean[k] = s / ch[k].size();
        for (double& v : ch[k]) v -= mean[k];
    }

    m_buf.fill(0.0, K * K);
    for (int i = 0; i < K; ++i) {
        for (int j = 0; j < K; ++j) {
            double sxy = 0, sxx = 0, syy = 0;
            for (int n = 0; n < ch[i].size(); ++n) {
                const double x = ch[i][n], y = ch[j][n];
                sxy += x * y; sxx += x * x; syy += y * y;
            }
            double rho = (sxx > 1e-9 && syy > 1e-9) ? sxy / qSqrt(sxx * syy) : 0.0;
            if (i != j) rho += qSin(m_phase * 3.1 + i * 12.9 + j * 7.7) * m_noise;
            if (rho >  1.00) rho =  1.00;
            if (rho < -0.40) rho = -0.40;      // 与 PM::kCorrMin 对齐
            m_buf[i * K + j] = rho;
        }
    }
    // 强制对称 + 对角线严格为 1
    for (int i = 0; i < K; ++i) {
        m_buf[i * K + i] = 1.0;
        for (int j = i + 1; j < K; ++j) {
            const double avg = 0.5 * (m_buf[i*K+j] + m_buf[j*K+i]);
            m_buf[i*K+j] = avg; m_buf[j*K+i] = avg;
        }
    }
    // 负相关强化，让绿色档真正铺开
    for (int i = 0; i < K; ++i) {
        for (int j = 0; j < K; ++j) {
            if (m_buf[i * K + j] < 0.0) m_buf[i * K + j] *= 1.45;
        }
    }

    m_zMin = PM::kCorrMin;  m_zMax = PM::kCorrMax;   // -0.42 / 1.00
    emit frameReady(m_buf);
}
