// PidTunerWidget.cpp
#include "widgets/PidTunerWidget.h"
#include "app/Theme.h"

#include <QDoubleSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QSignalBlocker>

PidTunerWidget::PidTunerWidget(QWidget *parent) : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(10);

    // 顶部: 读取 / 方案存取
    auto *topRow = new QHBoxLayout;
    auto *readBtn = new QPushButton(tr("读取当前"));
    auto *saveBtn = new QPushButton(tr("保存方案"));
    auto *loadBtn = new QPushButton(tr("载入方案"));
    topRow->addWidget(readBtn);
    topRow->addWidget(saveBtn);
    topRow->addWidget(loadBtn);
    root->addLayout(topRow);

    const char *loopNames[FL_LOOP_COUNT] = {"电流环", "速度环", "位置环"};
    for (int i = 0; i < FL_LOOP_COUNT; ++i) {
        auto *box = new QGroupBox(tr(loopNames[i]));
        auto *g = new QGridLayout(box);
        g->setHorizontalSpacing(6);
        g->setVerticalSpacing(4);

        auto mkSpin = [&](double max, int dec) {
            auto *s = new QDoubleSpinBox;
            s->setRange(0, max);
            s->setDecimals(dec);
            s->setMaximumWidth(90);
            return s;
        };
        m_kp[i] = mkSpin(10000, 4);
        m_ki[i] = mkSpin(10000, 4);
        m_kd[i] = mkSpin(10000, 4);
        m_out[i] = mkSpin(10000, 2);
        m_int[i] = mkSpin(10000, 2);

        g->addWidget(new QLabel(QStringLiteral("Kp")), 0, 0);
        g->addWidget(m_kp[i], 0, 1);
        g->addWidget(new QLabel(QStringLiteral("Ki")), 0, 2);
        g->addWidget(m_ki[i], 0, 3);
        g->addWidget(new QLabel(QStringLiteral("Kd")), 1, 0);
        g->addWidget(m_kd[i], 1, 1);
        g->addWidget(new QLabel(tr("输出限")), 1, 2);
        g->addWidget(m_out[i], 1, 3);
        g->addWidget(new QLabel(tr("积分限")), 2, 0);
        g->addWidget(m_int[i], 2, 1);

        auto *applyBtn = new QPushButton(tr("应用"));
        g->addWidget(applyBtn, 2, 3);
        connect(applyBtn, &QPushButton::clicked, this, [this, i]() { applyLoop(i); });

        root->addWidget(box);
    }

    // 阶跃响应测试
    auto *stepBox = new QGroupBox(tr("阶跃响应测试 (速度环)"));
    auto *sv = new QVBoxLayout(stepBox);
    auto *sr = new QHBoxLayout;
    m_stepRpm = new QDoubleSpinBox;
    m_stepRpm->setRange(-100000, 100000);
    m_stepRpm->setValue(500);
    m_stepRpm->setSuffix(QStringLiteral(" rpm"));
    m_stepRpm->setMaximumWidth(130);   // 数值框收窄, 给按钮留空间
    auto *stepBtn = new QPushButton(tr("阶跃测试"));
    auto *stopBtn = new QPushButton(tr("停止"));
    sr->addWidget(m_stepRpm);
    sr->addWidget(stepBtn);
    sr->addWidget(stopBtn);
    sr->addStretch();
    sv->addLayout(sr);
    m_stepResult = new QLabel(tr("上升 — / 超调 — / 调节 — / 稳态 —"));
    m_stepResult->setWordWrap(true);
    sv->addWidget(m_stepResult);
    root->addWidget(stepBox);
    root->addStretch();

    connect(readBtn, &QPushButton::clicked, this, &PidTunerWidget::requestParamsRequested);
    connect(stepBtn, &QPushButton::clicked, this, [this]() {
        emit stepTestRequested((float)m_stepRpm->value());
    });
    connect(stopBtn, &QPushButton::clicked, this, &PidTunerWidget::stepStopRequested);

    // 保存方案
    connect(saveBtn, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getSaveFileName(
            this, tr("保存 PID 方案"), QStringLiteral("foc_pid.json"),
            tr("JSON (*.json)"));
        if (path.isEmpty()) return;
        QJsonArray arr;
        for (int i = 0; i < FL_LOOP_COUNT; ++i) {
            fl_pid_t p = gather(i);
            QJsonObject o{{"kp", p.kp}, {"ki", p.ki}, {"kd", p.kd},
                          {"out_limit", p.out_limit}, {"integ_limit", p.integ_limit}};
            arr.append(o);
        }
        QJsonObject root{{"loops", arr}};
        QFile f(path);
        if (f.open(QIODevice::WriteOnly))
            f.write(QJsonDocument(root).toJson());
    });

    // 载入方案
    connect(loadBtn, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("载入 PID 方案"), QString(), tr("JSON (*.json)"));
        if (path.isEmpty()) return;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return;
        auto doc = QJsonDocument::fromJson(f.readAll());
        auto arr = doc.object().value("loops").toArray();
        for (int i = 0; i < FL_LOOP_COUNT && i < arr.size(); ++i) {
            auto o = arr[i].toObject();
            QSignalBlocker b1(m_kp[i]), b2(m_ki[i]), b3(m_kd[i]), b4(m_out[i]), b5(m_int[i]);
            m_kp[i]->setValue(o.value("kp").toDouble());
            m_ki[i]->setValue(o.value("ki").toDouble());
            m_kd[i]->setValue(o.value("kd").toDouble());
            m_out[i]->setValue(o.value("out_limit").toDouble());
            m_int[i]->setValue(o.value("integ_limit").toDouble());
        }
        for (int i = 0; i < FL_LOOP_COUNT; ++i) applyLoop(i);  // 自动下发
    });
}

fl_pid_t PidTunerWidget::gather(int loop) const
{
    fl_pid_t p;
    p.kp = (float)m_kp[loop]->value();
    p.ki = (float)m_ki[loop]->value();
    p.kd = (float)m_kd[loop]->value();
    p.out_limit = (float)m_out[loop]->value();
    p.integ_limit = (float)m_int[loop]->value();
    return p;
}

void PidTunerWidget::applyLoop(int loop)
{
    emit pidChanged((quint8)loop, gather(loop));
}

void PidTunerWidget::setParams(const fl_params_t &p)
{
    for (int i = 0; i < FL_LOOP_COUNT; ++i) {
        QSignalBlocker b1(m_kp[i]), b2(m_ki[i]), b3(m_kd[i]), b4(m_out[i]), b5(m_int[i]);
        m_kp[i]->setValue(p.pid[i].kp);
        m_ki[i]->setValue(p.pid[i].ki);
        m_kd[i]->setValue(p.pid[i].kd);
        m_out[i]->setValue(p.pid[i].out_limit);
        m_int[i]->setValue(p.pid[i].integ_limit);
    }
}

void PidTunerWidget::setStepRunning(bool running)
{
    if (running)
        m_stepResult->setText(tr("测量中…"));
}

void PidTunerWidget::setStepStopped()
{
    m_stepResult->setText(tr("已停止"));
}

void PidTunerWidget::setStepMetrics(const StepMetrics &m)
{
    if (!m.valid) { m_stepResult->setText(tr("数据不足, 无法分析")); return; }
    m_stepResult->setText(tr("上升 %1 s / 超调 %2% / 调节 %3 s / 稳态误差 %4")
                              .arg(m.riseTime, 0, 'f', 3)
                              .arg(m.overshoot, 0, 'f', 1)
                              .arg(m.settlingTime, 0, 'f', 3)
                              .arg(m.steadyError, 0, 'f', 2));
}
