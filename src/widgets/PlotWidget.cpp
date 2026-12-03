// PlotWidget.cpp
#include "widgets/PlotWidget.h"
#include "app/Theme.h"

#include <QChart>
#include <QChartView>
#include <QLineSeries>
#include <QValueAxis>
#include <QCheckBox>
#include <QComboBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QTimer>
#include <QFileDialog>
#include <QTextStream>
#include <QFile>
#include <QWheelEvent>
#include <QMouseEvent>
#include <limits>
#include <algorithm>

// ===================== ZoomableChartView =====================

ZoomableChartView::ZoomableChartView(QChart *chart, std::function<void()> onUserChanged,
                                     std::function<void()> onReset, QWidget *parent)
    : QChartView(chart, parent),
      m_onUserChanged(std::move(onUserChanged)),
      m_onReset(std::move(onReset))
{
    setRubberBand(QChartView::NoRubberBand);
    // 抗锯齿保持开启: 数据限窗后序列点数有界(实测 60s 窗口稳态重绘约 6ms,
    // 关 AA 仅省 ~1.5ms), 对延迟没有实质影响; 清晰度收益明显。
    setRenderHint(QPainter::Antialiasing, true);
    setMouseTracking(true);
}

static QValueAxis *axisOf(QChart *chart, Qt::Orientation o)
{
    const auto axes = chart->axes(o);
    for (QAbstractAxis *a : axes)
        if (auto *v = qobject_cast<QValueAxis *>(a)) return v;
    return nullptr;
}

// 以光标位置为中心缩放两个坐标轴
void ZoomableChartView::zoomAt(QPointF pos, qreal factor)
{
    QValueAxis *axX = axisOf(chart(), Qt::Horizontal);
    QValueAxis *axY = axisOf(chart(), Qt::Vertical);
    if (!axX || !axY) return;

    const QRectF plot = chart()->plotArea();
    if (plot.width() < 1 || plot.height() < 1 || !plot.contains(pos)) return;

    factor = qBound(0.2, factor, 5.0);
    const QPointF scene = mapToScene(pos.toPoint());

    // 光标处的数据值 (线性轴: 按占位比例插值)
    const double xc = axX->min() + (scene.x() - plot.left()) / plot.width() * (axX->max() - axX->min());
    const double yc = axY->min() + (plot.bottom() - scene.y()) / plot.height() * (axY->max() - axY->min());

    const double newXSpan = (axX->max() - axX->min()) * factor;
    const double newYSpan = (axY->max() - axY->min()) * factor;

    const double fx = (axX->max() - axX->min()) < 1e-12 ? 0.5
                       : (xc - axX->min()) / (axX->max() - axX->min());
    const double fy = (axY->max() - axY->min()) < 1e-12 ? 0.5
                       : (yc - axY->min()) / (axY->max() - axY->min());

    axX->setRange(xc - fx * newXSpan, xc + (1 - fx) * newXSpan);
    axY->setRange(yc - fy * newYSpan, yc + (1 - fy) * newYSpan);

    if (m_onUserChanged) m_onUserChanged();
}

void ZoomableChartView::wheelEvent(QWheelEvent *e)
{
    // 向上 = 放大 (缩小量程)
    const qreal factor = e->angleDelta().y() > 0 ? 0.8 : 1.25;
    zoomAt(e->position(), factor);
    e->accept();
}

void ZoomableChartView::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && chart()->plotArea().contains(e->position())) {
        m_panning = true;
        m_lastPos = e->position();
        setCursor(Qt::ClosedHandCursor);
        e->accept();
        return;
    }
    QChartView::mousePressEvent(e);
}

void ZoomableChartView::mouseMoveEvent(QMouseEvent *e)
{
    if (m_panning) {
        QValueAxis *axX = axisOf(chart(), Qt::Horizontal);
        QValueAxis *axY = axisOf(chart(), Qt::Vertical);
        const QRectF plot = chart()->plotArea();
        const QPointF d = e->position() - m_lastPos;
        if (axX && axY && plot.width() > 1 && plot.height() > 1) {
            const double dxVal = -d.x() / plot.width() * (axX->max() - axX->min());
            const double dyVal =  d.y() / plot.height() * (axY->max() - axY->min());
            axX->setRange(axX->min() + dxVal, axX->max() + dxVal);
            axY->setRange(axY->min() + dyVal, axY->max() + dyVal);
            if (m_onUserChanged) m_onUserChanged();
        }
        m_lastPos = e->position();
        e->accept();
        return;
    }
    QChartView::mouseMoveEvent(e);
}

void ZoomableChartView::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_panning) {
        m_panning = false;
        unsetCursor();
        e->accept();
        return;
    }
    QChartView::mouseReleaseEvent(e);
}

void ZoomableChartView::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (m_onReset) m_onReset();
    e->accept();
}

// 裁剪批大小按时间窗分级。遥测默认 100Hz, 各档批大小对应约 0.6~5s 的数据量:
// 批太小会每帧都挪动 QLineSeries (removePoints 有 O(n) 位移), 批太大则序列里
// 长时间挂着窗口外的冗余点、拖慢全量重绘。各档冗余均控制在窗口点数的 ~13% 以内。
static int trimBatchFor(double windowSec)
{
    if (windowSec <= 5)  return 64;
    if (windowSec <= 10) return 128;
    if (windowSec <= 20) return 256;
    if (windowSec <= 30) return 256;
    return 512;
}

// ===================== PlotWidget =====================

PlotWidget::PlotWidget(QWidget *parent) : QWidget(parent)
{
    m_chart = new QChart;
    m_chart->legend()->hide();
    m_chart->setBackgroundBrush(QBrush(theme::bg1));
    m_chart->setPlotAreaBackgroundBrush(QBrush(theme::bg0));
    m_chart->setPlotAreaBackgroundVisible(true);
    m_chart->setMargins(QMargins(4, 4, 4, 4));

    m_axX = new QValueAxis;
    m_axY = new QValueAxis;
    for (QValueAxis *ax : {m_axX, m_axY}) {
        ax->setLabelsColor(theme::muted);
        ax->setGridLineColor(theme::grid);
        ax->setLinePenColor(theme::grid);
        QFont f = ax->labelsFont(); f.setPointSizeF(8.5); ax->setLabelsFont(f);
    }
    m_axX->setTitleText(QStringLiteral("时间 (s)"));
    m_axX->setTitleBrush(QBrush(theme::muted));
    m_axX->setRange(0, m_window);
    m_axY->setRange(-1, 1);
    m_chart->addAxis(m_axX, Qt::AlignBottom);
    m_chart->addAxis(m_axY, Qt::AlignLeft);

    m_view = new ZoomableChartView(m_chart,
        [this]() { m_manualView = true; },                 // 用户缩放/平移
        [this]() { resetView(); });                        // 双击复位

    // 控制条
    auto *ctrl = new QHBoxLayout;
    auto *pauseBtn = new QPushButton(tr("暂停"));
    pauseBtn->setCheckable(true);
    auto *clearBtn = new QPushButton(tr("清空"));
    auto *csvBtn = new QPushButton(tr("导出CSV"));
    auto *resetBtn = new QPushButton(tr("复位视图"));
    resetBtn->setToolTip(tr("恢复滚动时间窗 (也可双击图表复位)"));
    auto *winCombo = new QComboBox;
    for (int s : {5, 10, 20, 30, 60}) winCombo->addItem(tr("%1 s").arg(s), s);
    winCombo->setCurrentText(QStringLiteral("10 s"));

    ctrl->addWidget(new QLabel(tr("时间窗:")));
    ctrl->addWidget(winCombo);
    ctrl->addWidget(pauseBtn);
    ctrl->addWidget(clearBtn);
    ctrl->addWidget(resetBtn);
    ctrl->addWidget(csvBtn);
    ctrl->addSpacing(12);
    m_legendRow = new QHBoxLayout;
    ctrl->addLayout(m_legendRow);
    ctrl->addStretch();

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->addLayout(ctrl);
    root->addWidget(m_view, 1);

    connect(pauseBtn, &QPushButton::toggled, this, &PlotWidget::setPaused);
    connect(clearBtn, &QPushButton::clicked, this, &PlotWidget::clearData);
    connect(resetBtn, &QPushButton::clicked, this, &PlotWidget::resetView);
    connect(csvBtn, &QPushButton::clicked, this, &PlotWidget::exportCsv);
    connect(winCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this, winCombo](int) {
                m_window = winCombo->currentData().toDouble();
                m_trimBatch = trimBatchFor(m_window);
                resetView();
            });

    m_clock.start();
    auto *flushTimer = new QTimer(this);
    flushTimer->setInterval(33);   // ~30 FPS 刷新
    connect(flushTimer, &QTimer::timeout, this, &PlotWidget::flush);
    flushTimer->start();
}

void PlotWidget::addSeries(const QString &key, const QString &label,
                           const QColor &color, bool visibleByDefault)
{
    Series s;
    s.line = new QLineSeries;
    s.line->setName(label);
    s.line->setPen(QPen(color, 2));
    s.label = label;
    s.visible = visibleByDefault;
    m_chart->addSeries(s.line);
    s.line->attachAxis(m_axX);
    s.line->attachAxis(m_axY);
    s.line->setVisible(visibleByDefault);

    // 图例复选框
    auto *cb = new QCheckBox(label);
    cb->setChecked(visibleByDefault);
    QString style = QStringLiteral("QCheckBox{color:%1;} QCheckBox::indicator:checked{background:%1;border-color:%1;}")
                        .arg(color.name());
    cb->setStyleSheet(style);
    s.toggle = cb;
    QLineSeries *lineptr = s.line;
    connect(cb, &QCheckBox::toggled, this, [this, key, lineptr](bool on) {
        lineptr->setVisible(on);
        if (m_series.contains(key)) m_series[key].visible = on;
    });
    m_legendRow->addWidget(cb);

    m_series.insert(key, s);
    m_order.append(key);
}

void PlotWidget::addSample(const QString &key, double value)
{
    if (m_paused) return;
    auto it = m_series.find(key);
    if (it == m_series.end()) return;
    double t = m_clock.elapsed() / 1000.0;
    it->buffer.append(QPointF(t, value));
}

void PlotWidget::flush()
{
    if (m_paused) return;
    const double now = m_clock.elapsed() / 1000.0;
    const double tmin = now - m_window;

    // 数据只保留当前时间窗内的部分: QtCharts 重绘会遍历序列的全部点(不只窗口内),
    // 序列越长每帧重绘越慢, 阻塞事件循环后 ping 往返延迟读数就会虚高。
    // 裁剪: 自有 data 存储 + 二分定位 + 攒够一批(m_trimBatch)再动 QLineSeries,
    // 每帧只扫可见窗口内的点。
    for (const QString &key : m_order) {
        Series &s = m_series[key];
        if (!s.buffer.isEmpty()) {
            s.line->append(s.buffer);
            s.data.append(s.buffer);
            s.buffer.clear();
        }
        auto cut = std::lower_bound(s.data.cbegin(), s.data.cend(), tmin,
                                    [](const QPointF &p, double x) { return p.x() < x; });
        const int stale = int(cut - s.data.cbegin());
        if (stale >= m_trimBatch) {
            s.data.remove(0, stale);
            s.line->removePoints(0, stale);
        }
    }

    if (m_manualView) return;   // 用户正在缩放/平移, 不自动调整坐标轴

    m_axX->setRange(qMax(0.0, tmin), qMax(m_window, now));

    double ymin = std::numeric_limits<double>::max();
    double ymax = std::numeric_limits<double>::lowest();
    bool any = false;
    for (const QString &key : m_order) {
        const Series &s = m_series[key];
        if (!s.visible || s.data.isEmpty()) continue;
        auto it = std::lower_bound(s.data.cbegin(), s.data.cend(), tmin,
                                   [](const QPointF &p, double x) { return p.x() < x; });
        for (; it != s.data.cend(); ++it) {
            ymin = qMin(ymin, it->y());
            ymax = qMax(ymax, it->y());
            any = true;
        }
    }

    if (any) {
        if (ymax - ymin < 1e-6) { ymin -= 1; ymax += 1; }
        double pad = (ymax - ymin) * 0.12;
        m_axY->setRange(ymin - pad, ymax + pad);
    }
}

void PlotWidget::resetView()
{
    m_manualView = false;
    const double now = m_clock.elapsed() / 1000.0;
    m_axX->setRange(qMax(0.0, now - m_window), qMax(m_window, now));
    // Y 轴将在下一次 flush 时自适应
}

void PlotWidget::clearData()
{
    for (const QString &key : m_order) {
        m_series[key].line->clear();
        m_series[key].buffer.clear();
        m_series[key].data.clear();
    }
    m_clock.restart();
    m_manualView = false;
    m_axX->setRange(0, m_window);
}

void PlotWidget::exportCsv()
{
    const QString path = QFileDialog::getSaveFileName(
        this, tr("导出曲线数据"), QStringLiteral("foc_plot.csv"),
        tr("CSV 文件 (*.csv)"));
    if (path.isEmpty()) return;

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream ts(&f);

    // 表头
    ts << "t";
    for (const QString &key : m_order) ts << "," << m_series[key].label;
    ts << "\n";

    // 各序列采样同步, 按索引对齐导出
    int n = 0;
    for (const QString &key : m_order)
        n = qMax(n, m_series[key].data.size());
    for (int i = 0; i < n; ++i) {
        double t = 0;
        for (const QString &key : m_order) {
            const QVector<QPointF> &pts = m_series[key].data;
            if (i < pts.size()) { t = pts[i].x(); break; }
        }
        ts << QString::number(t, 'f', 4);
        for (const QString &key : m_order) {
            const QVector<QPointF> &pts = m_series[key].data;
            ts << ",";
            if (i < pts.size()) ts << QString::number(pts[i].y(), 'f', 6);
        }
        ts << "\n";
    }
    f.close();
}
