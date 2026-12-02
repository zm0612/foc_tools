// SerialTransport.cpp
#include "transport/SerialTransport.h"
#include <QSerialPort>
#include <QSerialPortInfo>

SerialTransport::SerialTransport(const QString &portName, qint32 baud, QObject *parent)
    : ITransport(parent), m_portName(portName), m_baud(baud)
{
    m_port = new QSerialPort(this);
    connect(m_port, &QSerialPort::readyRead, this, &SerialTransport::onReadyRead);
    connect(m_port, &QSerialPort::errorOccurred, this, &SerialTransport::onErrorOccurred);
}

SerialTransport::~SerialTransport() { close(); }

bool SerialTransport::open()
{
    m_port->setPortName(m_portName);
    m_port->setBaudRate(m_baud);
    m_port->setDataBits(QSerialPort::Data8);
    m_port->setParity(QSerialPort::NoParity);
    m_port->setStopBits(QSerialPort::OneStop);
    m_port->setFlowControl(QSerialPort::NoFlowControl);
    if (!m_port->open(QIODevice::ReadWrite)) {
        emit errorOccurred(tr("打开串口 %1 失败: %2").arg(m_portName, m_port->errorString()));
        return false;
    }
    m_port->clear();
    emit opened();
    return true;
}

void SerialTransport::close()
{
    if (m_port && m_port->isOpen()) {
        m_port->close();
        emit closed();
    }
}

bool SerialTransport::isOpen() const { return m_port && m_port->isOpen(); }

qint64 SerialTransport::write(const QByteArray &data)
{
    if (!isOpen()) return -1;
    return m_port->write(data);
}

QString SerialTransport::description() const
{
    return tr("串口 %1 @ %2").arg(m_portName).arg(m_baud);
}

void SerialTransport::onReadyRead()
{
    const QByteArray data = m_port->readAll();
    if (!data.isEmpty()) emit dataReceived(data);
}

void SerialTransport::onErrorOccurred()
{
    const auto err = m_port->error();
    if (err == QSerialPort::NoError) return;
    emit errorOccurred(m_port->errorString());
    // 设备被拔出等致命错误 -> 关闭
    if (err == QSerialPort::ResourceError || err == QSerialPort::DeviceNotFoundError) {
        if (m_port->isOpen()) { m_port->close(); emit closed(); }
    }
}

QStringList SerialTransport::availablePorts()
{
    QStringList list;
    for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts())
        list << info.portName();
    return list;
}

QList<qint32> SerialTransport::commonBaudRates()
{
    return { 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600, 1000000, 2000000 };
}
