// ConnectionBar.cpp
#include "widgets/ConnectionBar.h"
#include "transport/SerialTransport.h"
#include "transport/TcpTransport.h"
#include "sim/MotorSimulator.h"

#include <QComboBox>
#include <QStackedWidget>
#include <QLineEdit>
#include <QSpinBox>
#include <QPushButton>
#include <QToolButton>
#include <QLabel>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QTimer>
#include <algorithm>

ConnectionBar::ConnectionBar(QWidget *parent) : QWidget(parent)
{
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(8, 6, 8, 6);
    root->setSpacing(8);

    m_typeCombo = new QComboBox;
    m_typeCombo->addItem(tr("仿真器"));
    m_typeCombo->addItem(tr("串口"));
    m_typeCombo->addItem(tr("TCP/WiFi"));
    root->addWidget(new QLabel(tr("连接:")));
    root->addWidget(m_typeCombo);

    // ---- 串口页 ----
    auto *serialPage = new QWidget;
    auto *sl = new QHBoxLayout(serialPage);
    sl->setContentsMargins(0, 0, 0, 0);
    m_portCombo = new QComboBox;
    m_portCombo->setMinimumWidth(130);
    m_portCombo->setEditable(true);
    m_refreshBtn = new QToolButton;
    m_refreshBtn->setText(QStringLiteral("⟳"));
    m_refreshBtn->setToolTip(tr("刷新串口列表"));
    m_baudCombo = new QComboBox;
    for (qint32 b : SerialTransport::commonBaudRates())
        m_baudCombo->addItem(QString::number(b), b);
    m_baudCombo->setCurrentText(QStringLiteral("921600"));
    sl->addWidget(new QLabel(tr("端口:")));
    sl->addWidget(m_portCombo);
    sl->addWidget(m_refreshBtn);
    sl->addWidget(new QLabel(tr("波特率:")));
    sl->addWidget(m_baudCombo);
    sl->addStretch(1);   // 多余空间压到右侧, 避免下拉框被撑开

    // ---- TCP 页 ----
    auto *tcpPage = new QWidget;
    auto *tl = new QHBoxLayout(tcpPage);
    tl->setContentsMargins(0, 0, 0, 0);
    m_hostEdit = new QLineEdit(QStringLiteral("127.0.0.1"));
    m_hostEdit->setMinimumWidth(110);
    m_hostEdit->setMaximumWidth(150);   // 缩短主机输入框, 别撑满整行
    m_tcpPortSpin = new QSpinBox;
    m_tcpPortSpin->setRange(1, 65535);
    m_tcpPortSpin->setValue(5555);
    tl->addWidget(new QLabel(tr("主机:")));
    tl->addWidget(m_hostEdit);
    tl->addWidget(new QLabel(tr("端口:")));
    tl->addWidget(m_tcpPortSpin);
    tl->addStretch(1);   // 多余空间压到右侧

    // ---- 仿真页 (空) ----
    auto *simPage = new QWidget;
    auto *simL = new QHBoxLayout(simPage);
    simL->setContentsMargins(0, 0, 0, 0);
    simL->addWidget(new QLabel(tr("内置电机仿真 (无需硬件)")));

    m_stack = new QStackedWidget;
    m_stack->addWidget(simPage);     // index 0 -> 仿真器
    m_stack->addWidget(serialPage);  // index 1 -> 串口
    m_stack->addWidget(tcpPage);     // index 2 -> TCP
    root->addWidget(m_stack, 1);

    m_connectBtn = new QPushButton(tr("连接"));
    m_connectBtn->setObjectName(QStringLiteral("connectButton"));
    m_connectBtn->setMinimumWidth(90);
    root->addWidget(m_connectBtn);

    root->addStretch();

    m_statusDot = new QLabel(QStringLiteral("●"));
    m_statusText = new QLabel(tr("未连接"));
    m_rateLabel = new QLabel;
    m_latencyLabel = new QLabel;
    m_rateLabel->setMinimumWidth(90);
    m_latencyLabel->setMinimumWidth(90);
    root->addWidget(m_statusDot);
    root->addWidget(m_statusText);
    root->addWidget(m_rateLabel);
    root->addWidget(m_latencyLabel);

    connect(m_typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ConnectionBar::onTypeChanged);
    connect(m_refreshBtn, &QToolButton::clicked, this, &ConnectionBar::refreshPorts);
    connect(m_connectBtn, &QPushButton::clicked, this, &ConnectionBar::onConnectClicked);

    m_typeCombo->setCurrentIndex(1);   // 默认"串口": 启动即显示串口号/波特率选择
    refreshPorts();
    setLinkState(MotorLink::Disconnected);

    // 周期扫描串口列表 (热插拔检测): 不关软件也能发现新插入/拔出的串口
    m_portScanTimer = new QTimer(this);
    m_portScanTimer->setInterval(1000);
    connect(m_portScanTimer, &QTimer::timeout, this, &ConnectionBar::refreshPorts);
    m_portScanTimer->start();
}

void ConnectionBar::selectKind(int index)
{
    if (index >= 0 && index < m_typeCombo->count())
        m_typeCombo->setCurrentIndex(index);
}

void ConnectionBar::onTypeChanged(int index)
{
    m_stack->setCurrentIndex(index);
}

// 串口排序优先级: 外部 USB 串口优先, 主板内置串口靠后
static int portPriority(const QString &name)
{
    if (name.contains("ttyUSB") || name.contains("ttyACM") ||
        name.contains("ttyTHS") || name.contains("cu."))
        return 0;   // 外部 USB 串口 (用户最想连的)
    if (name.contains("ttyS"))
        return 2;   // 主板内置串口
    return 1;       // 虚拟串口 / 其它 (如 socat 的 pts)
}

static QStringList sortPorts(QStringList ports)
{
    std::sort(ports.begin(), ports.end(), [](const QString &a, const QString &b) {
        const int pa = portPriority(a), pb = portPriority(b);
        if (pa != pb) return pa < pb;
        return a < b;
    });
    return ports;
}

void ConnectionBar::refreshPorts()
{
    const QString cur = m_portCombo->currentText();

    QStringList ports = sortPorts(SerialTransport::availablePorts());

    // 列表没变化则不动, 避免打断正在进行的下拉选择/手输
    QStringList currentItems;
    for (int i = 0; i < m_portCombo->count(); ++i)
        currentItems << m_portCombo->itemText(i);
    if (currentItems == ports)
        return;

    m_portCombo->clear();
    m_portCombo->addItems(ports);

    // 保持当前选择 (若仍存在于新列表)
    if (!cur.isEmpty() && ports.contains(cur)) {
        m_portCombo->setCurrentText(cur);
        return;
    }

    // 已连接时不自动改选 (组合框已被禁用)
    if (m_state != MotorLink::Disconnected)
        return;

    // 有外部 USB 串口则优先选中第一个; 没有外部串口就留空 (但仍都列在下拉里)
    if (!ports.isEmpty() && portPriority(ports.first()) == 0)
        m_portCombo->setCurrentIndex(0);
}

ITransport *ConnectionBar::buildTransport()
{
    switch (m_typeCombo->currentIndex()) {
    case 1: { // 串口
        const QString port = m_portCombo->currentText().trimmed();
        qint32 baud = m_baudCombo->currentData().isValid()
                          ? m_baudCombo->currentData().toInt()
                          : m_baudCombo->currentText().toInt();
        return new SerialTransport(port, baud);
    }
    case 2: { // TCP
        return new TcpTransport(m_hostEdit->text().trimmed(),
                                (quint16)m_tcpPortSpin->value());
    }
    default: // 仿真器
        return new MotorSimulator();
    }
}

void ConnectionBar::onConnectClicked()
{
    if (m_state == MotorLink::Disconnected) {
        ITransport *t = buildTransport();
        if (t) emit connectRequested(t);
    } else {
        emit disconnectRequested();
    }
}

void ConnectionBar::setLinkState(MotorLink::State s)
{
    m_state = s;
    const bool busy = (s != MotorLink::Disconnected);
    m_typeCombo->setEnabled(!busy);
    m_stack->setEnabled(!busy);

    switch (s) {
    case MotorLink::Disconnected:
        m_statusDot->setStyleSheet(QStringLiteral("color:#888;"));
        m_statusText->setText(tr("未连接"));
        m_connectBtn->setText(tr("连接"));
        m_rateLabel->clear();
        m_latencyLabel->clear();
        break;
    case MotorLink::Connecting:
        m_statusDot->setStyleSheet(QStringLiteral("color:#e0b020;"));
        m_statusText->setText(tr("连接中…"));
        m_connectBtn->setText(tr("断开"));
        break;
    case MotorLink::Connected:
        m_statusDot->setStyleSheet(QStringLiteral("color:#28d07a;"));
        m_statusText->setText(tr("已连接"));
        m_connectBtn->setText(tr("断开"));
        break;
    }
}

void ConnectionBar::setRate(double hz)
{
    m_rateLabel->setText(tr("遥测 %1 Hz").arg(hz, 0, 'f', 0));
}

void ConnectionBar::setLatency(double ms)
{
    m_latencyLabel->setText(tr("延迟 %1 ms").arg(ms, 0, 'f', 1));
}

void ConnectionBar::setStale(bool stale)
{
    if (stale) {
        m_statusDot->setStyleSheet(QStringLiteral("color:#e05050;"));
        m_statusText->setText(tr("无数据!"));
    } else if (m_state == MotorLink::Connected) {
        m_statusDot->setStyleSheet(QStringLiteral("color:#28d07a;"));
        m_statusText->setText(tr("已连接"));
    }
}
