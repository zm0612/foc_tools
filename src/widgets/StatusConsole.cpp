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
    m_log->setMaximumBlockCount(5000);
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

    connect(clearBtn, &QPushButton::clicked, m_log, &QPlainTextEdit::clear);
    auto doSend = [this]() {
        const QString t = m_input->text();
        if (!t.isEmpty()) { emit sendTextRequested(t); m_input->clear(); }
    };
    connect(sendBtn, &QPushButton::clicked, this, doSend);
    connect(m_input, &QLineEdit::returnPressed, this, doSend);
    connect(pingBtn, &QPushButton::clicked, this, &StatusConsole::pingRequested);
    connect(paramsBtn, &QPushButton::clicked, this, &StatusConsole::requestParamsRequested);
}

void StatusConsole::append(const QString &html)
{
    m_log->appendHtml(html);
    if (m_autoscroll->isChecked())
        m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
}

static QString payloadToText(const QByteArray &p, bool hex)
{
    if (hex) return p.toHex(' ').toUpper();
    return QStringLiteral("%1 字节").arg(p.size());
}

void StatusConsole::logFrameSent(int type, const QByteArray &payload)
{
    append(QStringLiteral("<span style='color:#5ad1ff'>→ %1</span> "
                          "<span style='color:#888'>%2</span>")
               .arg(foc::msgTypeName(type), payloadToText(payload, m_hex->isChecked())));
}

void StatusConsole::logFrameReceived(int type, const QByteArray &payload)
{
    if (type == FL_MSG_TELEMETRY && !m_showTelem->isChecked())
        return;  // 默认抑制高频遥测帧
    append(QStringLiteral("<span style='color:#28d07a'>← %1</span> "
                          "<span style='color:#888'>%2</span>")
               .arg(foc::msgTypeName(type), payloadToText(payload, m_hex->isChecked())));
}

void StatusConsole::logMcuMessage(int level, const QString &msg)
{
    const char *color = level >= 2 ? "#e05050" : (level == 1 ? "#e0b020" : "#cccccc");
    append(QStringLiteral("<span style='color:%1'>[MCU] %2</span>")
               .arg(QLatin1String(color), msg.toHtmlEscaped()));
}

void StatusConsole::logEvent(const QString &text)
{
    append(QStringLiteral("<span style='color:#c080ff'>· %1</span>").arg(text.toHtmlEscaped()));
}
