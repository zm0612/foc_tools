// SimServer.h -- 把 MotorSimulator 放到 TCP/串口服务端后面 (无头联调用)
#pragma once

#include <QObject>
#include <QString>

class QTcpServer;
class QSerialPort;
class MotorSimulator;

class SimServer : public QObject
{
    Q_OBJECT
public:
    explicit SimServer(QObject *parent = nullptr);

    bool listenTcp(quint16 port);                     // 每个客户端一个仿真器
    bool openSerial(const QString &dev, qint32 baud); // 单个仿真器绑定串口

private slots:
    void onNewConnection();

private:
    QTcpServer  *m_tcp = nullptr;
    QSerialPort *m_serial = nullptr;
    MotorSimulator *m_serialSim = nullptr;
};
