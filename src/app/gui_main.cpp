// gui_main.cpp -- GUI 入口 (QApplication + 主窗口)
#include <QApplication>
#include <QTimer>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QLinearGradient>
#include <QtMath>
#include "app/MainWindow.h"
#include "app/Theme.h"
#include "transport/TcpTransport.h"
#include "transport/SerialTransport.h"

// 解析 "tcp:HOST:PORT" / "serial:DEV[:BAUD]" 为传输对象
static ITransport *transportFromSpec(const QString &spec)
{
    const int sep = spec.indexOf(QLatin1Char(':'));
    if (sep < 0) return nullptr;
    const QString kind = spec.left(sep);
    const QString rest = spec.mid(sep + 1);
    if (kind == QLatin1String("tcp")) {
        const int c = rest.lastIndexOf(QLatin1Char(':'));
        if (c < 0) return nullptr;
        return new TcpTransport(rest.left(c), (quint16)rest.mid(c + 1).toUShort());
    }
    if (kind == QLatin1String("serial")) {
        const int c = rest.lastIndexOf(QLatin1Char(':'));
        QString dev = rest; qint32 baud = 921600;
        if (c > 0) {
            bool ok = false; qint32 b = rest.mid(c + 1).toInt(&ok);
            if (ok) { dev = rest.left(c); baud = b; }
        }
        return new SerialTransport(dev, baud);
    }
    return nullptr;
}

int runGui(int argc, char **argv, bool simulate,
           const QString &shotPath, int shotDelayMs, const QString &connectSpec)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("foc-tools"));
    QApplication::setOrganizationName(QStringLiteral("foc_tools"));
    QApplication::setApplicationDisplayName(QStringLiteral("FOC 电机上位机"));
    theme::apply(&app);

    MainWindow w;
    w.show();
    if (!connectSpec.isEmpty()) {
        if (ITransport *t = transportFromSpec(connectSpec))
            w.autoConnect(t);
    } else if (simulate) {
        w.startSimulator(!shotPath.isEmpty());   // 截图模式顺带演示旋转
    }

    // 自测/截图模式: 跑一会儿后抓图退出 (无头冒烟测试用)
    if (!shotPath.isEmpty()) {
        QTimer::singleShot(shotDelayMs, &w, [&w, shotPath]() {
            const QImage img = w.grab().toImage();
            if (img.save(shotPath))
                std::fprintf(stderr, "已保存截图: %s\n", shotPath.toLocal8Bit().constData());
            else
                std::fprintf(stderr, "保存截图失败: %s\n", shotPath.toLocal8Bit().constData());
            QApplication::quit();
        });
    }

    return app.exec();
}

// --make-icon: 自绘应用图标 (FOC 字形), 保存为 PNG
int runMakeIcon(int argc, char **argv, const QString &path)
{
    QApplication app(argc, argv);
    const int S = 256;
    QImage img(S, S, QImage::Format_ARGB32);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 圆角底
    QLinearGradient bg(0, 0, 0, S);
    bg.setColorAt(0, QColor(0x18, 0x20, 0x30));
    bg.setColorAt(1, QColor(0x0a, 0x0e, 0x16));
    QPainterPath bgPath;
    bgPath.addRoundedRect(QRectF(6, 6, S - 12, S - 12), 44, 44);
    p.fillPath(bgPath, bg);
    p.setPen(QPen(theme::grid, 2));
    p.drawPath(bgPath);

    p.translate(S / 2.0, S / 2.0);
    p.scale(1, -1);
    const double R = S * 0.36;

    // 定子环
    p.setPen(QPen(theme::cyan, 6));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(0, 0), R, R);
    // 三相弧
    const double pos[3] = {90, 210, 330};
    const QColor pc[3] = {theme::cyan, theme::amber, theme::cyan};
    const QRectF rr(-R, -R, 2 * R, 2 * R);
    for (int i = 0; i < 3; ++i) {
        p.setPen(QPen(pc[i], 12, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(rr, int((pos[i] - 24) * 16), int(48 * 16));
    }

    // 转子磁条 (旋转)
    p.save();
    p.rotate(35);
    double ml = R * 0.62, mh = R * 0.34;
    QLinearGradient ng(0, 0, ml, 0);
    ng.setColorAt(0, QColor(0x8a, 0x20, 0x2a)); ng.setColorAt(1, theme::red);
    p.setBrush(ng); p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(0, -mh, ml, 2 * mh), 6, 6);
    QLinearGradient sg(0, 0, -ml, 0);
    sg.setColorAt(0, QColor(0x1d, 0x3a, 0x6a)); sg.setColorAt(1, theme::blue);
    p.setBrush(sg);
    p.drawRoundedRect(QRectF(-ml, -mh, ml, 2 * mh), 6, 6);
    p.restore();

    // 电流矢量箭头
    p.save();
    p.rotate(125);
    QColor g = theme::cyan; g.setAlphaF(0.3);
    p.setPen(QPen(g, 12, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(0, 0), QPointF(R * 0.95, 0));
    p.setPen(QPen(theme::cyan, 6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(0, 0), QPointF(R * 0.78, 0));
    QPainterPath ah;
    ah.moveTo(R * 0.98, 0); ah.lineTo(R * 0.78, 12); ah.lineTo(R * 0.78, -12); ah.closeSubpath();
    p.setBrush(theme::cyan); p.setPen(Qt::NoPen); p.drawPath(ah);
    p.restore();

    // 中心
    p.setBrush(theme::fg); p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(0, 0), 7, 7);
    p.end();

    bool ok = img.save(path);
    std::fprintf(stderr, ok ? "已生成图标: %s\n" : "图标生成失败: %s\n",
                 path.toLocal8Bit().constData());
    return ok ? 0 : 1;
}
