// GaugeWidget.h -- 圆形仪表 (自绘): 量程弧 + 指针 + 数值, 可设目标标记与告警区
#pragma once

#include <QWidget>
#include <QString>

class GaugeWidget : public QWidget
{
    Q_OBJECT
public:
    explicit GaugeWidget(const QString &title, const QString &unit,
                         double min, double max, QWidget *parent = nullptr);

    void setRange(double min, double max);
    void setValue(double v);
    void setTarget(double v);        // 目标标记 (NaN 隐藏)
    void setWarnAbove(double v);     // 超过此值进入告警色 (NaN 关闭)
    void setDecimals(int d) { m_decimals = d; update(); }
    void setSymmetric(bool s) { m_symmetric = s; update(); }  // 双向量程(如速度±)
    void setTitle(const QString &t) { m_title = t; update(); }
    void setUnit(const QString &u) { m_unit = u; update(); }

    QSize sizeHint() const override { return {190, 150}; }
    QSize minimumSizeHint() const override { return {120, 110}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString m_title, m_unit;
    double m_min, m_max;
    double m_value = 0, m_target = 0, m_warn = 0;
    bool m_hasTarget = false, m_hasWarn = false, m_symmetric = false;
    int m_decimals = 0;
};
