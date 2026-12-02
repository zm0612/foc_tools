// ITransport.h -- 传输层抽象接口 (串口 / TCP / 仿真器共用)
#pragma once

#include <QObject>
#include <QByteArray>
#include <QString>

class ITransport : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    ~ITransport() override = default;

    virtual bool open() = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    // 发送字节 (PC -> 对端)。返回写入字节数, 失败返回 -1
    virtual qint64 write(const QByteArray &data) = 0;
    // 人类可读的连接描述, 用于状态显示
    virtual QString description() const = 0;

signals:
    void opened();
    void closed();
    // 收到对端字节 (对端 -> PC)
    void dataReceived(const QByteArray &data);
    void errorOccurred(const QString &message);
};
