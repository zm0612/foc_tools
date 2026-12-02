// StatusConsole.h -- 报文/日志控制台: 收发帧显示(可切Hex)、发送自定义命令
#pragma once

#include <QWidget>

class QPlainTextEdit;
class QCheckBox;
class QLineEdit;
class QPushButton;

class StatusConsole : public QWidget
{
    Q_OBJECT
public:
    explicit StatusConsole(QWidget *parent = nullptr);

public slots:
    void logFrameSent(int type, const QByteArray &payload);
    void logFrameReceived(int type, const QByteArray &payload);
    void logMcuMessage(int level, const QString &msg);
    void logEvent(const QString &text);        // 连接/断开/错误等事件

signals:
    void sendTextRequested(const QString &text);
    void pingRequested();
    void requestParamsRequested();

private:
    void append(const QString &html);

    QPlainTextEdit *m_log = nullptr;
    QCheckBox *m_hex = nullptr;
    QCheckBox *m_autoscroll = nullptr;
    QCheckBox *m_showTelem = nullptr;
    QLineEdit *m_input = nullptr;
};
