// PlotWidget.h -- QtCharts 实时多曲线: 缓冲刷新、时间窗滚动(数据只保留窗口内)、暂停、CSV 导出、鼠标缩放/拖动
#pragma once

#include <QWidget>
#include <QChartView>
#include <QElapsedTimer>
#include <QVector>
#include <QPointF>
#include <QHash>
#include <functional>

class QChart;
class QLineSeries;
class QValueAxis;
class QCheckBox;
class QComboBox;
class QHBoxLayout;
class QWheelEvent;
class QMouseEvent;

// 支持滚轮缩放(以光标为中心) + 左键拖动平移 + 双击复位的图表视图。
// 用户交互通过回调通知 PlotWidget (进入手动视图模式)。
class ZoomableChartView : public QChartView
{
public:
    ZoomableChartView(QChart *chart, std::function<void()> onUserChanged,
                      std::function<void()> onReset, QWidget *parent = nullptr);

protected:
    void wheelEvent(QWheelEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private:
    void zoomAt(QPointF pos, qreal factor);

    std::function<void()> m_onUserChanged;
    std::function<void()> m_onReset;
    bool m_panning = false;
    QPointF m_lastPos;
};

class PlotWidget : public QWidget
{
    Q_OBJECT
public:
    explicit PlotWidget(QWidget *parent = nullptr);

    // 注册一条曲线
    void addSeries(const QString &key, const QString &label, const QColor &color,
                   bool visibleByDefault = true);
    // 追加采样 (使用内部统一时间基)
    void addSample(const QString &key, double value);

public slots:
    void clearData();
    void exportCsv();
    void setPaused(bool p) { m_paused = p; }
    void resetView();               // 退出手动缩放/平移, 恢复滚动时间窗

private slots:
    void flush();

private:
    struct Series {
        QLineSeries *line = nullptr;
        QVector<QPointF> buffer;   // 待刷入 QLineSeries 的点
        QVector<QPointF> data;     // 自有点存储 (与 line 同步, 供扫描/导出, 免去每帧拷贝 points())
        QCheckBox *toggle = nullptr;
        QString label;
        bool visible = true;
    };

    QChart *m_chart = nullptr;
    ZoomableChartView *m_view = nullptr;
    QValueAxis *m_axX = nullptr;
    QValueAxis *m_axY = nullptr;

    QHash<QString, Series> m_series;
    QStringList m_order;           // 保持插入顺序 (供 CSV 列序)
    QHBoxLayout *m_legendRow = nullptr;

    QElapsedTimer m_clock;
    double m_window = 10.0;        // 显示时间窗(秒); 数据只保留窗口内的部分, 随窗口选择联动
    int    m_trimBatch = 128;      // 裁剪批大小(点数): 过期点攒够一批才动一次 QLineSeries
    bool m_paused = false;
    bool m_manualView = false;     // 用户已缩放/平移, 暂停自动滚动与 Y 自适应
};
