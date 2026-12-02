// TcpTransport.cpp
#include "transport/TcpTransport.h"
#include <QTcpSocket>

TcpTransport::TcpTransport(const QString &host, quint16 port, QObject *parent)
    : ITransport(parent), m_host(host), m_port(port)
{
    m_sock = new QTcpSocket(this);
    connect(m_sock, &QTcpSocket::connected,    this, &TcpTransport::onConnected);
    connect(m_sock, &QTcpSocket::readyRead,     this, &TcpTransport::onReadyRead);
    connect(m_sock, &QTcpSocket::disconnected,  this, &TcpTransport::onDisconnected);
    connect(m_sock, &QTcpSocket::errorOccurred, this, &TcpTransport::onErrorOccurred);
}

TcpTransport::~TcpTransport() { close(); }

bool TcpTransport::open()
{
    m_sock->abort();
    m_sock->connectToHost(m_host, m_port);
    return true;   // 真正连上时发 opened()
}

void TcpTransport::close()
{
    if (m_sock && m_sock->state() != QAbstractSocket::UnconnectedState) {
        m_sock->disconnectFromHost();
        m_sock->abort();
    }
}

bool TcpTransport::isOpen() const
{
    return m_sock && m_sock->state() == QAbstractSocket::ConnectedState;
}

qint64 TcpTransport::write(const QByteArray &data)
{
    if (!isOpen()) return -1;
    return m_sock->write(data);
}

QString TcpTransport::description() const
{
    return tr("TCP %1:%2").arg(m_host).arg(m_port);
}

void TcpTransport::onConnected()      { emit opened(); }

void TcpTransport::onReadyRead()
{
    const QByteArray data = m_sock->readAll();
    if (!data.isEmpty()) emit dataReceived(data);
}

void TcpTransport::onDisconnected()   { emit closed(); }

void TcpTransport::onErrorOccurred()
{
    emit errorOccurred(m_sock->errorString());
    // 连接失败/被拒/超时(未处于已连接态) -> 通知上层回到未连接, 避免卡在"连接中"
    if (m_sock->state() != QAbstractSocket::ConnectedState)
        emit closed();
}
