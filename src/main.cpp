// main.cpp -- 入口
//
// 用法:
//   foc-tools                         启动 GUI (未连接, 手动选传输)
//   foc-tools --simulate              GUI, 自动连接内置仿真器 (无需硬件)
//   foc-tools --sim-server tcp:5555   无头: 仿真器 TCP 服务端
//   foc-tools --sim-server serial:/dev/pts/3[:921600]   无头: 仿真器绑定串口
#include <QString>
#include <QStringList>
#include <cstdio>

#include "sim/SimServer.h"

static void printUsage()
{
    std::printf(
        "FOC 电机上位机\n"
        "用法:\n"
        "  foc-tools                       启动 GUI (手动选择传输)\n"
        "  foc-tools --simulate            GUI + 内置仿真器自动连接\n"
        "  foc-tools --connect tcp:HOST:PORT        GUI 自动连 TCP\n"
        "  foc-tools --connect serial:DEV[:BAUD]    GUI 自动连串口\n"
        "  foc-tools --sim-server tcp:PORT 无头仿真器 TCP 服务端\n"
        "  foc-tools --sim-server serial:DEV[:BAUD]  无头仿真器绑定串口\n");
}

// 无头仿真服务端 (QCoreApplication, 不需要 GUI)
static int runSimServer(int argc, char **argv, const QString &spec);

int main(int argc, char **argv)
{
    // 预扫描参数, 决定 GUI 还是无头服务端
    QString simServerSpec;
    QString shotPath;
    QString iconPath;
    QString connectSpec;
    int shotDelayMs = 2500;
    bool simulate = false;
    for (int i = 1; i < argc; ++i) {
        QString a = QString::fromLocal8Bit(argv[i]);
        if (a == QLatin1String("--sim-server") && i + 1 < argc) {
            simServerSpec = QString::fromLocal8Bit(argv[++i]);
        } else if (a == QLatin1String("--simulate")) {
            simulate = true;
        } else if (a == QLatin1String("--connect") && i + 1 < argc) {
            connectSpec = QString::fromLocal8Bit(argv[++i]);
        } else if (a == QLatin1String("--shot") && i + 1 < argc) {
            shotPath = QString::fromLocal8Bit(argv[++i]);
            if (connectSpec.isEmpty()) simulate = true;   // 截图默认用仿真器
        } else if (a == QLatin1String("--shot-delay") && i + 1 < argc) {
            shotDelayMs = QString::fromLocal8Bit(argv[++i]).toInt();
        } else if (a == QLatin1String("--make-icon") && i + 1 < argc) {
            iconPath = QString::fromLocal8Bit(argv[++i]);
        } else if (a == QLatin1String("--help") || a == QLatin1String("-h")) {
            printUsage();
            return 0;
        }
    }

    if (!simServerSpec.isEmpty())
        return runSimServer(argc, argv, simServerSpec);

    if (!iconPath.isEmpty()) {
        extern int runMakeIcon(int argc, char **argv, const QString &path);
        return runMakeIcon(argc, argv, iconPath);
    }

    // ---- GUI 模式 ----
    // 延迟包含 GUI 头, 保持无头路径不依赖显示
    extern int runGui(int argc, char **argv, bool simulate,
                      const QString &shotPath, int shotDelayMs, const QString &connectSpec);
    return runGui(argc, argv, simulate, shotPath, shotDelayMs, connectSpec);
}

// ===================== 无头仿真服务端 =====================
#include <QCoreApplication>

static int runSimServer(int argc, char **argv, const QString &spec)
{
    QCoreApplication app(argc, argv);

    SimServer server;
    // spec: "tcp:PORT" 或 "serial:DEV[:BAUD]"
    const int sep = spec.indexOf(QLatin1Char(':'));
    const QString kind = sep < 0 ? spec : spec.left(sep);
    const QString rest = sep < 0 ? QString() : spec.mid(sep + 1);

    bool ok = false;
    if (kind == QLatin1String("tcp")) {
        ok = server.listenTcp((quint16)rest.toUShort());
    } else if (kind == QLatin1String("serial")) {
        // rest = DEV[:BAUD]
        const int s2 = rest.lastIndexOf(QLatin1Char(':'));
        QString dev = rest;
        qint32 baud = 921600;
        if (s2 > 0) {   // 注意 /dev/pts/3 自身无冒号
            bool isNum = false;
            qint32 b = rest.mid(s2 + 1).toInt(&isNum);
            if (isNum) { dev = rest.left(s2); baud = b; }
        }
        ok = server.openSerial(dev, baud);
    } else {
        std::fprintf(stderr, "未知 sim-server 规格: %s\n", spec.toLocal8Bit().constData());
    }

    if (!ok) return 1;
    std::printf("仿真服务端运行中 (%s)，Ctrl-C 结束。\n", spec.toLocal8Bit().constData());
    return app.exec();
}
