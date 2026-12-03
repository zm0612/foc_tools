// StatusConsole.cpp
#include "widgets/StatusConsole.h"
#include "core/Types.h"

#include <QPlainTextEdit>
#include <QCheckBox>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollBar>
#include <QFontDatabase>
#include <QTimer>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextBlock>

StatusConsole::StatusConsole(QWidget *parent) : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    // 顶部工具条
    auto *tools = new QHBoxLayout;
    m_hex = new QCheckBox(tr("Hex"));
    m_showTelem = new QCheckBox(tr("显示遥测帧"));
    m_autoscroll = new QCheckBox(tr("自动滚动"));
    m_autoscroll->setChecked(true);
    auto *clearBtn = new QPushButton(tr("清空"));
    tools->addWidget(m_hex);
    tools->addWidget(m_showTelem);
    tools->addWidget(m_autoscroll);
    tools->addStretch();
    tools->addWidget(clearBtn);
    root->addLayout(tools);

    // 日志区
    m_log = new QPlainTextEdit;
    m_log->setReadOnly(true);
    m_log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    root->addWidget(m_log, 1);

    // 发送区
    auto *send = new QHBoxLayout;
    m_input = new QLineEdit;
    m_input->setPlaceholderText(tr("输入文本命令后回车发送 (对端需支持 TEXT)…"));
    auto *sendBtn = new QPushButton(tr("发送"));
    auto *pingBtn = new QPushButton(tr("Ping"));
    auto *paramsBtn = new QPushButton(tr("请求参数"));
    send->addWidget(m_input, 1);
    send->addWidget(sendBtn);
    send->addWidget(pingBtn);
    send->addWidget(paramsBtn);
    root->addLayout(send);

    // 批量刷入定时器: 高频帧不逐条 append, 攒一小批一次性写入, 避免阻塞事件循环
    m_flushTimer = new QTimer(this);
    m_flushTimer->setInterval(40);
    m_flushTimer->setSingleShot(true);
    connect(m_flushTimer, &QTimer::timeout, this, &StatusConsole::flushPending);

    connect(clearBtn, &QPushButton::clicked, this, [this]() {
        m_pending.clear();
        m_log->clear();
        m_lastKind = -1;
        m_lastKey.clear();
        m_lastHtml.clear();
        m_lastCount = 0;
    });
    auto doSend = [this]() {
        const QString t = m_input->text();
        if (!t.isEmpty()) { emit sendTextRequested(t); m_input->clear(); }
    };
    connect(sendBtn, &QPushButton::clicked, this, doSend);
    connect(m_input, &QLineEdit::returnPressed, this, doSend);
    connect(pingBtn, &QPushButton::clicked, this, &StatusConsole::pingRequested);
    connect(paramsBtn, &QPushButton::clicked, this, &StatusConsole::requestParamsRequested);
}

void StatusConsole::enqueue(int kind, const QByteArray &key, const QString &html)
{
    // 连续相同的帧/文本合并为一行 "×N" (遥测洪泛时保持界面流畅)
    if (!m_pending.isEmpty() && m_pending.last().kind == kind && m_pending.last().key == key) {
        m_pending.last().count++;
        m_pending.last().html = html;   // 内容刷新为最新一帧的载荷
        return;
    }
    if (m_pending.size() >= 200) {
        flushPending();   // 极端洪泛时立即冲刷, 防止队列无界增长
    }
    Pending p;
    p.kind = kind;
    p.key = key;
    p.html = html;
    m_pending.append(p);
    if (!m_flushTimer->isActive()) m_flushTimer->start();
}

void StatusConsole::rewriteLastLine()
{
    QTextCursor c(m_log->document());
    c.movePosition(QTextCursor::End);
    if (c.block().text().isEmpty() && c.position() > 0)
        c.movePosition(QTextCursor::PreviousBlock);   // 空尾块 → 上移到最后一行内容
    c.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
    c.insertHtml(m_lastHtml + QStringLiteral("<span style='color:#8893a8'> ×%1</span>")
                                  .arg(m_lastCount));
}

void StatusConsole::flushPending()
{
    if (m_pending.isEmpty()) return;
    for (const Pending &p : m_pending) {
        if (p.kind == m_lastKind && p.key == m_lastKey) {
            // 与上一批的最后一行相同 (遥测帧类型不变): 原地更新计数, 不新增行
            m_lastCount += p.count;
            m_lastHtml = p.html;
            rewriteLastLine();
        } else {
            m_log->appendHtml(p.html + (p.count > 1
                ? QStringLiteral("<span style='color:#8893a8'> ×%1</span>").arg(p.count)
                : QString()));
            m_lastKind = p.kind;
            m_lastKey = p.key;
            m_lastHtml = p.html;
            m_lastCount = p.count;
        }
    }
    m_pending.clear();
    trimLog();
    if (m_autoscroll->isChecked()) {
        // 光标移到末尾即滚动到底, 比逐次 setValue(maximum) 便宜得多
        QTextCursor c = m_log->textCursor();
        c.movePosition(QTextCursor::End);
        m_log->setTextCursor(c);
    }
}

void StatusConsole::trimLog()
{
    const int maxBlocks = 5000;
    QTextDocument *doc = m_log->document();
    const int n = doc->blockCount();
    if (n <= maxBlocks) return;
    // 一次游标操作整批删除最旧的 n-maxBlocks 行
    // (setMaximumBlockCount 是每追加一行删一行, 高频时非常昂贵)
    QTextCursor cur(doc);
    cur.movePosition(QTextCursor::Start);
    cur.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor, n - maxBlocks);
    cur.removeSelectedText();
}

static QString payloadToText(const QByteArray &p, bool hex)
{
    if (hex) return p.toHex(' ').toUpper();
    return QStringLiteral("%1 字节").arg(p.size());
}

void StatusConsole::logFrameSent(int type, const QByteArray &payload)
{
    QByteArray key = QByteArray("S") + QByteArray::number(type) + ':' + payload;
    enqueue(0, key,
            QStringLiteral("<span style='color:#5ad1ff'>→ %1</span> "
                           "<span style='color:#888'>%2</span>")
                .arg(foc::msgTypeName(type), payloadToText(payload, m_hex->isChecked())));
}

void StatusConsole::logFrameReceived(int type, const QByteArray &payload)
{
    if (type == FL_MSG_TELEMETRY && !m_showTelem->isChecked())
        return;  // 默认抑制高频遥测帧
    // 遥测帧载荷逐帧变化, 只按类型合并 (连续多帧折叠为一行 ×N, 显示最新一帧载荷)
    QByteArray key = (type == FL_MSG_TELEMETRY)
                         ? QByteArray("R") + QByteArray::number(type)
                         : QByteArray("R") + QByteArray::number(type) + ':' + payload;
    enqueue(1, key,
            QStringLiteral("<span style='color:#28d07a'>← %1</span> "
                           "<span style='color:#888'>%2</span>")
                .arg(foc::msgTypeName(type), payloadToText(payload, m_hex->isChecked())));
}

void StatusConsole::logMcuMessage(int level, const QString &msg)
{
    const char *color = level >= 2 ? "#e05050" : (level == 1 ? "#e0b020" : "#cccccc");
    enqueue(2, QByteArray::number(level) + ':' + msg.toUtf8(),
            QStringLiteral("<span style='color:%1'>[MCU] %2</span>")
                .arg(QLatin1String(color), msg.toHtmlEscaped()));
}

void StatusConsole::logEvent(const QString &text)
{
    enqueue(3, text.toUtf8(),
            QStringLiteral("<span style='color:#c080ff'>· %1</span>").arg(text.toHtmlEscaped()));
}
