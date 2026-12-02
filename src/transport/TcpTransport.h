// TcpTransport.h -- 基于 QTcpSocket 的 WiFi/TCP 传输
#pragma once

#include "transport/ITransport.h"

class QTcpSocket;

class TcpTransport : public ITransport
{
    Q_OBJECT
public:
    TcpTransport(const QString &host, quint16 port, QObject *parent = nullptr);
    ~TcpTransport() override;

    bool open() override;        // 异步连接; 成功后发 opened()
    void close() override;
    bool isOpen() const override;
    qint64 write(const QByteArray &data) override;
    QString description() const override;

private slots:
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void onErrorOccurred();

private:
    QTcpSocket *m_sock = nullptr;
    QString  m_host;
    quint16  m_port;
};
