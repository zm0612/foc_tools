// SerialTransport.h -- 基于 QSerialPort 的串口传输
#pragma once

#include "transport/ITransport.h"
#include <QStringList>

class QSerialPort;

class SerialTransport : public ITransport
{
    Q_OBJECT
public:
    SerialTransport(const QString &portName, qint32 baud, QObject *parent = nullptr);
    ~SerialTransport() override;

    bool open() override;
    void close() override;
    bool isOpen() const override;
    qint64 write(const QByteArray &data) override;
    QString description() const override;

    // 可用串口列表 (port name)
    static QStringList availablePorts();
    // 常用波特率
    static QList<qint32> commonBaudRates();

private slots:
    void onReadyRead();
    void onErrorOccurred();

private:
    QSerialPort *m_port = nullptr;
    QString m_portName;
    qint32  m_baud;
};
