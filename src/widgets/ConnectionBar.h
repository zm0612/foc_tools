// ConnectionBar.h -- 顶部连接栏: 选择传输(仿真/串口/TCP)、连接、显示链路状态
#pragma once

#include <QWidget>
#include "link/MotorLink.h"

class QComboBox;
class QStackedWidget;
class QLineEdit;
class QSpinBox;
class QPushButton;
class QToolButton;
class QLabel;
class QTimer;
class ITransport;

class ConnectionBar : public QWidget
{
    Q_OBJECT
public:
    explicit ConnectionBar(QWidget *parent = nullptr);

    void setLinkState(MotorLink::State s);
    void setRate(double hz);
    void setLatency(double ms);
    void setStale(bool stale);
    void selectKind(int index);   // 0=仿真器 1=串口 2=TCP (供 --simulate 等回填显示)

signals:
    void connectRequested(ITransport *transport);
    void disconnectRequested();

private slots:
    void refreshPorts();
    void onConnectClicked();
    void onTypeChanged(int index);

private:
    ITransport *buildTransport();

    QComboBox      *m_typeCombo = nullptr;
    QStackedWidget *m_stack = nullptr;

    QComboBox   *m_portCombo = nullptr;
    QToolButton *m_refreshBtn = nullptr;
    QComboBox   *m_baudCombo = nullptr;

    QLineEdit *m_hostEdit = nullptr;
    QSpinBox  *m_tcpPortSpin = nullptr;

    QPushButton *m_connectBtn = nullptr;
    QLabel *m_statusDot = nullptr;
    QLabel *m_statusText = nullptr;
    QLabel *m_rateLabel = nullptr;
    QLabel *m_latencyLabel = nullptr;

    QTimer *m_portScanTimer = nullptr;   // 周期刷新串口列表 (热插拔检测)

    MotorLink::State m_state = MotorLink::Disconnected;
};
