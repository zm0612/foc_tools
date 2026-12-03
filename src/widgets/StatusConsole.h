// StatusConsole.h -- 报文/日志控制台: 收发帧显示(可切Hex)、发送自定义命令
#pragma once

#include <QWidget>
#include <QByteArray>
#include <QVector>

class QPlainTextEdit;
class QCheckBox;
class QLineEdit;
class QPushButton;
class QTimer;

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
    // 入队一条日志行; 与上一条相同的帧/文本合并计数 (高频遥测不会拖慢界面)
    void enqueue(int kind, const QByteArray &key, const QString &html);
    void flushPending();   // 把队列批量写入文本框 (定时触发, 约 25 Hz)
    void trimLog();        // 超过上限时整批裁掉最旧的行
    void rewriteLastLine(); // 用 m_last* 重写最后一行 (跨批次合并计数)

    QPlainTextEdit *m_log = nullptr;
    QCheckBox *m_hex = nullptr;
    QCheckBox *m_autoscroll = nullptr;
    QCheckBox *m_showTelem = nullptr;
    QLineEdit *m_input = nullptr;
    QTimer *m_flushTimer = nullptr;

    struct Pending {
        int kind = 0;
        QByteArray key;    // 去重键: 类型 + 载荷/文本 (遥测帧只用类型, 载荷每帧都变)
        QString html;      // 单行内容 (重复时末尾追加 ×N)
        int count = 1;
    };
    QVector<Pending> m_pending;

    // 最后写入的一行 (跨批次继续合并)
    int m_lastKind = -1;
    QByteArray m_lastKey;
    QString m_lastHtml;    // 不含计数
    int m_lastCount = 0;
};
