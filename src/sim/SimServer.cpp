// SimServer.cpp
#include "sim/SimServer.h"
#include "sim/MotorSimulator.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QSerialPort>
#include <QDebug>

SimServer::SimServer(QObject *parent) : QObject(parent) {}

bool SimServer::listenTcp(quint16 port)
{
    m_tcp = new QTcpServer(this);
    connect(m_tcp, &QTcpServer::newConnection, this, &SimServer::onNewConnection);
    if (!m_tcp->listen(QHostAddress::Any, port)) {
        qWarning() << "仿真服务端监听失败:" << m_tcp->errorString();
        return false;
    }
    qInfo() << "仿真器 TCP 服务端已监听端口" << port;
    return true;
}

void SimServer::onNewConnection()
{
    while (m_tcp->hasPendingConnections()) {
        QTcpSocket *sock = m_tcp->nextPendingConnection();
        auto *sim = new MotorSimulator(sock);  // 随 socket 一起析构

        // 对端命令 -> 仿真器
        connect(sock, &QTcpSocket::readyRead, sim, [sock, sim]() {
            sim->write(sock->readAll());
        });
        // 仿真器遥测 -> 对端
        connect(sim, &MotorSimulator::dataReceived, sock, [sock](const QByteArray &d) {
            sock->write(d);
        });
        connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);

        sim->open();
        qInfo() << "仿真客户端已连接:" << sock->peerAddress().toString();
    }
}

bool SimServer::openSerial(const QString &dev, qint32 baud)
{
    m_serial = new QSerialPort(this);
    m_serial->setPortName(dev);
    m_serial->setBaudRate(baud);
    if (!m_serial->open(QIODevice::ReadWrite)) {
        qWarning() << "仿真器打开串口失败:" << m_serial->errorString();
        return false;
    }
    m_serialSim = new MotorSimulator(this);
    connect(m_serial, &QSerialPort::readyRead, m_serialSim, [this]() {
        m_serialSim->write(m_serial->readAll());
    });
    connect(m_serialSim, &MotorSimulator::dataReceived, m_serial, [this](const QByteArray &d) {
        m_serial->write(d);
    });
    m_serialSim->open();
    qInfo() << "仿真器已绑定串口" << dev << "@" << baud;
    return true;
}
