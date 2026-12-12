#ifndef COLORMAP_DEFS_H
#define COLORMAP_DEFS_H

#include <QColor>
#include <QVector>
#include <QPair>
#include <QString>

namespace CM {

inline QVector<QColor> palette()
{
    return QVector<QColor>()
        << QColor(0, 200, 0)
        << QColor(255, 230, 0)
        << QColor(255, 140, 0)
        << QColor(220, 0, 0);
}

inline int bandCount() { return palette().size(); }

inline int bandOf(double t)
{
    if (t <= 0.0) return 0;
    if (t >= 1.0) return bandCount() - 1;
    const int n = bandCount();
    int i = int(t * n);
    if (i < 0) i = 0;
    if (i >= n) i = n - 1;
    return i;
}

inline int indexOf(double value, double zMin, double zMax)
{
    const double w = zMax - zMin;
    if (w <= 0.0) return 0;
    return bandOf((value - zMin) / w);
}

inline QPair<double,double> bandRange(int i, double zMin, double zMax)
{
    const double w = (zMax - zMin) / double(bandCount());
    return QPair<double,double>(zMin + w * i, zMin + w * (i + 1));
}

inline QString bandName(int i)
{
    static const char* kName[4] = { "绿", "黄", "橙", "红" };
    if (i < 0) i = 0;
    if (i > 3) i = 3;
    return QString::fromUtf8(kName[i]);
}

} // namespace CM

namespace PM {
    const double kCorrMin = -0.42;
    const double kCorrMax =  1.00;
    const double kPresMin =  0.00;
    const double kPresMax = 30.00;
}

#endif // COLORMAP_DEFS_H
