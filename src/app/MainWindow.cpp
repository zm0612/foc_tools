// MainWindow.cpp (M4: 控制/PID + 阶跃测试 + 录制 + 设置)
#include "app/MainWindow.h"
#include "app/Theme.h"
#include "widgets/ConnectionBar.h"
#include "widgets/StatusConsole.h"
#include "widgets/GaugeWidget.h"
#include "widgets/MetricGaugeWidget.h"
#include "widgets/PlotWidget.h"
#include "widgets/ControlPanel.h"
#include "widgets/PidTunerWidget.h"
#include "core/Protocol.h"
#include "sim/MotorSimulator.h"

#include <QToolBar>
#include <QDockWidget>
#include <QTabWidget>
#include <QScrollArea>
#include <QFrame>
#include <QSplitter>
#include <QVBoxLayout>
#include <QLabel>
#include <QGroupBox>
#include <QStatusBar>
#include <QMenuBar>
#include <QMenu>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QTimer>
#include <QSettings>
#include <QCloseEvent>
#include <QMessageBox>
#include <QStringList>
#include <cmath>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(tr("FOC 电机上位机"));
    resize(1360, 860);
    setDockNestingEnabled(true);

    m_link = new MotorLink(this);
    m_clock.start();

    m_stepTimer = new QTimer(this);
    m_stepTimer->setSingleShot(true);
    connect(m_stepTimer, &QTimer::timeout, this, &MainWindow::finishStepTest);

    // 顶部连接栏
    m_conn = new ConnectionBar;
    auto *tb = new QToolBar(tr("连接"));
    tb->setObjectName(QStringLiteral("connToolbar"));
    tb->setMovable(false);
    tb->addWidget(m_conn);
    addToolBar(Qt::TopToolBarArea, tb);

    buildDocks();
    buildMenu();
    wireLink();

    statusBar()->showMessage(tr("就绪 — 选择传输并连接, 或用 --simulate 启动内置仿真"));

    // 恢复窗口布局 (版本号 3: 报文台改为中央分隔条后忽略旧存档)
    QSettings s;
    if (s.contains("geometry")) restoreGeometry(s.value("geometry").toByteArray());
    if (s.contains("windowState")) restoreState(s.value("windowState").toByteArray(), 3);
    // 恢复波形/报文分隔条位置 (用户手动调整的高度)
    if (s.contains("centerSplitState")) {
        if (auto *split = findChild<QSplitter *>(QStringLiteral("centerSplit")))
            split->restoreState(s.value("centerSplitState").toByteArray());
    }
}

MainWindow::~MainWindow() { stopRecording(); }

QWidget *MainWindow::buildMotorColumn()
{
    m_gRpm = new GaugeWidget(tr("转速"), QStringLiteral("rpm"), -2000, 2000);
    m_gAngle = new GaugeWidget(tr("角度"), QStringLiteral("°"), 0, 360);
    m_gAngle->setDecimals(0);
    m_gTemp = new GaugeWidget(tr("温度"), QStringLiteral("℃"), 0, 100);
    m_gTemp->setDecimals(1);
    m_gTemp->setWarnAbove(60);

    // 两个可通过下拉框选择指标内容的仪表 (同一行)
    m_metric1 = new MetricGaugeWidget;
    m_metric2 = new MetricGaugeWidget;
    m_metric2->selectMetric(3);   // 默认第二个显示"速度目标"

    // 状态标志 (紧凑)
    auto *flagsBox = new QGroupBox(tr("状态标志"));
    auto *fl = new QVBoxLayout(flagsBox);
    fl->setContentsMargins(8, 6, 8, 8);
    fl->setSpacing(2);
    m_flagsLabel = new QLabel(tr("—"));
    m_flagsLabel->setWordWrap(true);
    m_flagsLabel->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
    QFont ffl = m_flagsLabel->font();
    ffl.setPointSizeF(qMax(7.0, ffl.pointSizeF() - 2.0));
    m_flagsLabel->setFont(ffl);
    fl->addWidget(m_flagsLabel);

    auto *inner = new QWidget;
    auto *v = new QVBoxLayout(inner);
    v->setContentsMargins(6, 6, 6, 6);
    v->setSpacing(8);
    v->addWidget(m_gRpm);
    v->addWidget(m_gAngle);
    v->addWidget(m_gTemp);
    auto *metricRow = new QHBoxLayout;
    metricRow->setSpacing(8);
    metricRow->addWidget(m_metric1, 1);
    metricRow->addWidget(m_metric2, 1);
    v->addLayout(metricRow);
    v->addSpacing(16);          // 状态标志与上方仪表盘留出间距
    v->addWidget(flagsBox);
    v->addStretch();

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(inner);
    return scroll;
}

void MainWindow::buildDocks()
{
    // 中央: 实时曲线 (大) —— 波形是调试主视图
    m_plot = new PlotWidget;
    m_plot->addSeries(QStringLiteral("vel"), tr("速度(rpm)"), theme::green, true);
    m_plot->addSeries(QStringLiteral("vel_sp"), tr("速度目标"), theme::amber, true);
    m_plot->addSeries(QStringLiteral("iq"), tr("Iq(A)"), theme::cyan, true);
    m_plot->addSeries(QStringLiteral("id"), tr("Id(A)"), theme::muted, false);
    m_plot->addSeries(QStringLiteral("pos"), tr("角度(°)"), theme::blue, false);
    m_plot->addSeries(QStringLiteral("pos_sp"), tr("角度目标"), theme::magenta, false);
    m_plot->addSeries(QStringLiteral("iq_sp"), tr("Iq目标"), QColor(0x7f, 0xe9, 0xf5), false);
    m_plot->addSeries(QStringLiteral("uq"), tr("Uq(V)"), QColor(0xff, 0x8c, 0x5a), true);
    m_plot->addSeries(QStringLiteral("ud"), tr("Ud(V)"), theme::red, true);

    // 报文 / 日志: 与波形同宽, 放在中央垂直分隔条下方, 可拖动分隔条自由调整两边高度
    m_console = new StatusConsole;
    auto *centerSplit = new QSplitter(Qt::Vertical);
    centerSplit->setObjectName(QStringLiteral("centerSplit"));
    centerSplit->setChildrenCollapsible(false);
    centerSplit->addWidget(m_plot);
    centerSplit->addWidget(m_console);
    centerSplit->setStretchFactor(0, 3);
    centerSplit->setStretchFactor(1, 1);
    m_plot->setMinimumHeight(180);      // 波形再小也要能看到曲线
    m_console->setMinimumHeight(140);
    setCentralWidget(centerSplit);

    // 左侧: 控制 / PID 调参
    m_control = new ControlPanel;
    m_pid = new PidTunerWidget;
    auto *leftTabs = new QTabWidget;
    leftTabs->addTab(m_control, tr("控制"));
    leftTabs->addTab(m_pid, tr("PID 调参"));
    auto *leftDock = new QDockWidget(tr("操作"), this);
    leftDock->setObjectName(QStringLiteral("leftDock"));
    leftDock->setWidget(leftTabs);
    leftDock->setMinimumWidth(290);
    addDockWidget(Qt::LeftDockWidgetArea, leftDock);

    // 右侧: FOC 示意图 + 仪表 (一列)
    auto *rightDock = new QDockWidget(tr("电机 / 仪表"), this);
    rightDock->setObjectName(QStringLiteral("rightDock"));
    rightDock->setWidget(buildMotorColumn());
    rightDock->setMinimumWidth(300);
    addDockWidget(Qt::RightDockWidgetArea, rightDock);
}

void MainWindow::buildMenu()
{
    auto *fileMenu = menuBar()->addMenu(tr("文件(&F)"));
    auto *recStart = fileMenu->addAction(tr("开始记录遥测 (CSV)…"));
    auto *recStop = fileMenu->addAction(tr("停止记录"));
    recStop->setEnabled(false);
    fileMenu->addSeparator();
    auto *quitAct = fileMenu->addAction(tr("退出"));

    connect(recStart, &QAction::triggered, this, [this, recStart, recStop]() {
        startRecording();
        if (m_recordFile) { recStart->setEnabled(false); recStop->setEnabled(true); }
    });
    connect(recStop, &QAction::triggered, this, [this, recStart, recStop]() {
        stopRecording();
        recStart->setEnabled(true); recStop->setEnabled(false);
    });
    connect(quitAct, &QAction::triggered, this, &QWidget::close);

    auto *helpMenu = menuBar()->addMenu(tr("帮助(&H)"));
    connect(helpMenu->addAction(tr("关于")), &QAction::triggered, this, [this]() {
        QMessageBox::about(this, tr("关于 FOC 电机上位机"),
            tr("<b>FOC 电机上位机</b><br>"
               "串口/WiFi(TCP) 控制与可视化, 2D FOC 仪表盘 + PID 调参。<br>"
               "协议见 docs/protocol.md。"));
    });
}

void MainWindow::wireLink()
{
    connect(m_conn, &ConnectionBar::connectRequested, this, &MainWindow::onConnectRequested);
    connect(m_conn, &ConnectionBar::disconnectRequested, this, &MainWindow::onDisconnectRequested);

    connect(m_link, &MotorLink::stateChanged, this, &MainWindow::onStateChanged);
    connect(m_link, &MotorLink::telemetryRateChanged, m_conn, &ConnectionBar::setRate);
    connect(m_link, &MotorLink::telemetryRateChanged, this, [this](double hz) {
        m_telemetryRate = hz;
        updateMetricGauges();
    });
    connect(m_link, &MotorLink::latencyChanged, m_conn, &ConnectionBar::setLatency);
    connect(m_link, &MotorLink::linkStale, m_conn, &ConnectionBar::setStale);
    connect(m_link, &MotorLink::linkStale, this, [this](bool s) {
        if (s) m_console->logEvent(tr("链路超时: 未收到遥测"));
    });

    connect(m_link, &MotorLink::telemetry, this, &MainWindow::onTelemetry);
    connect(m_link, &MotorLink::params, this, &MainWindow::onParams);

    connect(m_link, &MotorLink::frameSent, m_console, &StatusConsole::logFrameSent);
    connect(m_link, &MotorLink::frameReceived, m_console, &StatusConsole::logFrameReceived);
    connect(m_link, &MotorLink::logMessage, m_console, &StatusConsole::logMcuMessage);
    connect(m_link, &MotorLink::errorMessage, this, [this](const QString &e) {
        m_console->logEvent(tr("错误: %1").arg(e));
        statusBar()->showMessage(tr("错误: %1").arg(e), 5000);
    });
    connect(m_console, &StatusConsole::sendTextRequested, m_link, &MotorLink::sendText);
    connect(m_console, &StatusConsole::pingRequested, this, [this]() {
        m_link->sendRaw(Protocol::ping(0x1234));
    });
    connect(m_console, &StatusConsole::requestParamsRequested, m_link, &MotorLink::requestParams);

    // 控制面板
    connect(m_control, &ControlPanel::modeRequested, m_link, &MotorLink::setMode);
    connect(m_control, &ControlPanel::enableRequested, m_link, &MotorLink::enable);
    connect(m_control, &ControlPanel::stopRequested, m_link, &MotorLink::stop);
    connect(m_control, &ControlPanel::targetRequested, m_link, &MotorLink::setTarget);

    // PID 面板
    connect(m_pid, &PidTunerWidget::pidChanged, this, [this](quint8 loop, const fl_pid_t &p) {
        m_link->setPid(loop, p);
        m_console->logEvent(tr("下发 %1: Kp=%2 Ki=%3 Kd=%4")
                                .arg(foc::loopName(loop)).arg(p.kp).arg(p.ki).arg(p.kd));
    });
    connect(m_pid, &PidTunerWidget::requestParamsRequested, m_link, &MotorLink::requestParams);
    connect(m_pid, &PidTunerWidget::stepTestRequested, this, &MainWindow::onStepTestRequested);
    connect(m_pid, &PidTunerWidget::stepStopRequested, this, &MainWindow::onStepStopRequested);
}

void MainWindow::onConnectRequested(ITransport *t)
{
    m_console->logEvent(tr("连接: %1").arg(t->description()));
    m_link->connectTransport(t);
}

void MainWindow::onDisconnectRequested()
{
    m_console->logEvent(tr("断开"));
    m_link->disconnectTransport();
}

void MainWindow::onStateChanged(MotorLink::State s)
{
    m_conn->setLinkState(s);
    switch (s) {
    case MotorLink::Connected:
        statusBar()->showMessage(tr("已连接: %1").arg(m_link->transportDescription()));
        m_console->logEvent(tr("已连接"));
        break;
    case MotorLink::Connecting:
        statusBar()->showMessage(tr("连接中…"));
        break;
    case MotorLink::Disconnected:
        statusBar()->showMessage(tr("未连接"));
        break;
    }
}

void MainWindow::onTelemetry(const fl_telemetry_t &t)
{
    m_telemetry = t;
    updateMetricGauges();

    m_gRpm->setValue(foc::radsToRpm(t.velocity));
    double adeg = std::fmod(foc::radToDeg(t.angle), 360.0);
    if (adeg < 0) adeg += 360.0;
    m_gAngle->setValue(adeg);
    m_gTemp->setValue(t.temperature);

    m_plot->addSample(QStringLiteral("vel"), foc::radsToRpm(t.velocity));
    m_plot->addSample(QStringLiteral("iq"), t.iq);
    m_plot->addSample(QStringLiteral("id"), t.id);
    m_plot->addSample(QStringLiteral("uq"), t.uq);
    m_plot->addSample(QStringLiteral("ud"), t.ud);
    m_plot->addSample(QStringLiteral("pos"), foc::radToDeg(t.angle));
    if (t.mode == FL_MODE_VELOCITY)
        m_plot->addSample(QStringLiteral("vel_sp"), foc::radsToRpm(t.target));
    else if (t.mode == FL_MODE_POSITION)
        m_plot->addSample(QStringLiteral("pos_sp"), foc::radToDeg(t.target));
    else if (t.mode == FL_MODE_TORQUE)
        m_plot->addSample(QStringLiteral("iq_sp"), t.target);

    m_control->setEnabledState(t.flags & FL_FLAG_ENABLED);

    // 阶跃分析
    if (m_step.active())
        m_step.add(m_clock.elapsed() / 1000.0, foc::radsToRpm(t.velocity));

    // 录制
    if (m_recordFile) {
        QTextStream ts(m_recordFile);
        ts << t.t_ms << ',' << t.angle << ',' << t.angle_el << ',' << t.velocity << ','
           << t.target << ',' << t.iq << ',' << t.id << ',' << t.uq << ',' << t.ud << ','
           << t.v_bus << ',' << t.i_bus << ',' << t.temperature << ','
           << t.mode << ',' << t.flags << '\n';
    }

    QStringList fl;
    if (t.flags & FL_FLAG_ENABLED)     fl << tr("使能");
    if (t.flags & FL_FLAG_OVERCURRENT) fl << tr("⚠过流");
    if (t.flags & FL_FLAG_OVERTEMP)    fl << tr("⚠过温");
    if (t.flags & FL_FLAG_UNDERVOLT)   fl << tr("⚠欠压");
    if (t.flags & FL_FLAG_OVERVOLT)    fl << tr("⚠过压");
    if (t.flags & FL_FLAG_FAULT)       fl << tr("⚠故障");
    m_flagsLabel->setText(fl.isEmpty() ? tr("正常") : fl.join(QStringLiteral("  ")));
}

void MainWindow::onParams(const fl_params_t &p)
{
    m_params = p;
    updateMetricGauges();

    m_velLimitRads = p.velocity_limit > 1 ? p.velocity_limit : 200.0;
    double rpm = foc::radsToRpm(m_velLimitRads);
    m_gRpm->setRange(-rpm, rpm);

    m_control->setLimits(m_velLimitRads, p.pid[FL_LOOP_CURRENT].out_limit);
    m_pid->setParams(p);

    m_console->logEvent(tr("收到参数: 极对数=%1, 母线额定=%2V, 速度上限=%3rpm")
                            .arg(p.pole_pairs).arg(p.v_bus_nominal, 0, 'f', 1)
                            .arg(rpm, 0, 'f', 0));
}

void MainWindow::updateMetricGauges()
{
    m_metric1->updateTelemetry(m_telemetry, m_params, m_telemetryRate);
    m_metric2->updateTelemetry(m_telemetry, m_params, m_telemetryRate);
}

void MainWindow::onStepTestRequested(float velocityRpm)
{
    if (!m_link->isConnected()) {
        statusBar()->showMessage(tr("请先连接再做阶跃测试"), 3000);
        return;
    }
    // 切速度模式 + 使能, 清空曲线, 下发阶跃
    m_control->setEnabledState(true);
    m_link->setMode(FL_MODE_VELOCITY);
    m_link->enable(true);
    m_plot->clearData();

    double startRpm = foc::radsToRpm(m_link->lastTelemetry().velocity);
    m_step.begin(startRpm, velocityRpm, m_clock.elapsed() / 1000.0);
    m_pid->setStepRunning(true);
    m_link->setTarget((float)foc::rpmToRads(velocityRpm));
    m_console->logEvent(tr("阶跃测试: %1 → %2 rpm").arg(startRpm, 0, 'f', 0).arg(velocityRpm, 0, 'f', 0));

    m_stepTimer->start(3000);   // 3s 后分析
}

void MainWindow::finishStepTest()
{
    if (!m_step.active()) return;
    StepMetrics m = m_step.compute();
    m_step.stop();
    m_pid->setStepMetrics(m);
    if (m.valid)
        m_console->logEvent(tr("阶跃结果: 上升%1s 超调%2% 调节%3s 稳态误差%4")
                                .arg(m.riseTime, 0, 'f', 3).arg(m.overshoot, 0, 'f', 1)
                                .arg(m.settlingTime, 0, 'f', 3).arg(m.steadyError, 0, 'f', 2));
}

void MainWindow::onStepStopRequested()
{
    // 阶跃测试区"停止": 与控制页急停一致 —— 发送 STOP 帧停机并同步界面状态
    if (m_step.active()) {
        m_step.stop();
        m_stepTimer->stop();
        m_pid->setStepStopped();
    }
    m_link->stop();
    m_control->setEnabledState(false);
    m_control->reflectMode(FL_MODE_IDLE);
    m_console->logEvent(tr("阶跃测试停止: 已发送 STOP"));
}

void MainWindow::startRecording()
{
    const QString path = QFileDialog::getSaveFileName(
        this, tr("记录遥测到 CSV"), QStringLiteral("foc_telemetry.csv"), tr("CSV (*.csv)"));
    if (path.isEmpty()) return;
    m_recordFile = new QFile(path, this);
    if (!m_recordFile->open(QIODevice::WriteOnly | QIODevice::Text)) {
        delete m_recordFile; m_recordFile = nullptr;
        statusBar()->showMessage(tr("无法打开文件记录"), 3000);
        return;
    }
    QTextStream ts(m_recordFile);
    ts << "t_ms,angle,angle_el,velocity,target,iq,id,uq,ud,v_bus,i_bus,temp,mode,flags\n";
    statusBar()->showMessage(tr("正在记录: %1").arg(path));
    m_console->logEvent(tr("开始记录遥测: %1").arg(path));
}

void MainWindow::stopRecording()
{
    if (!m_recordFile) return;
    m_recordFile->close();
    m_recordFile->deleteLater();
    m_recordFile = nullptr;
    m_console->logEvent(tr("停止记录"));
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    QSettings s;
    s.setValue("geometry", saveGeometry());
    s.setValue("windowState", saveState(3));
    if (auto *split = findChild<QSplitter *>(QStringLiteral("centerSplit")))
        s.setValue("centerSplitState", split->saveState());
    stopRecording();
    QMainWindow::closeEvent(e);
}

void MainWindow::autoConnect(ITransport *t)
{
    onConnectRequested(t);
}

void MainWindow::startSimulator(bool demoSpin)
{
    m_conn->selectKind(0);   // 连接栏显示"仿真器"
    onConnectRequested(new MotorSimulator());
    if (demoSpin) {
        m_control->reflectMode(FL_MODE_VELOCITY);
        m_control->setEnabledState(true);
        m_link->setMode(FL_MODE_VELOCITY);
        m_link->enable(true);
        m_link->setTarget(60.0f);
    }
}
