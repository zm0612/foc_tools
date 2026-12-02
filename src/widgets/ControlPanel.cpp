// ControlPanel.cpp
#include "widgets/ControlPanel.h"
#include "app/Theme.h"

#include <QButtonGroup>
#include <QPushButton>
#include <QSlider>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QSignalBlocker>

ControlPanel::ControlPanel(QWidget *parent) : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(10);

    // ---- 模式 ----
    auto *modeBox = new QGroupBox(tr("控制模式"));
    auto *mg = new QGridLayout(modeBox);
    m_modeGroup = new QButtonGroup(this);
    const struct { const char *name; quint8 mode; } modes[] = {
        {"停机", FL_MODE_IDLE}, {"力矩", FL_MODE_TORQUE},
        {"速度", FL_MODE_VELOCITY}, {"位置", FL_MODE_POSITION},
    };
    for (int i = 0; i < 4; ++i) {
        auto *b = new QPushButton(tr(modes[i].name));
        b->setCheckable(true);
        m_modeGroup->addButton(b, modes[i].mode);
        mg->addWidget(b, i / 2, i % 2);
    }
    m_modeGroup->button(FL_MODE_IDLE)->setChecked(true);
    root->addWidget(modeBox);

    // ---- 驱动 / 急停 ----
    auto *drvBox = new QGroupBox(tr("驱动器"));
    auto *dv = new QVBoxLayout(drvBox);
    m_enableBtn = new QPushButton(tr("使能驱动器"));
    m_enableBtn->setCheckable(true);
    auto *estop = new QPushButton(tr("急停 STOP"));
    estop->setObjectName(QStringLiteral("estopButton"));
    dv->addWidget(m_enableBtn);
    dv->addWidget(estop);
    root->addWidget(drvBox);

    // ---- 目标 ----
    auto *tgtBox = new QGroupBox(tr("目标设定"));
    auto *tv = new QVBoxLayout(tgtBox);
    auto *row = new QHBoxLayout;
    m_spin = new QDoubleSpinBox;
    m_spin->setDecimals(1);
    m_spin->setRange(-100000, 100000);
    m_unitLabel = new QLabel(QStringLiteral("rpm"));
    row->addWidget(m_spin, 1);
    row->addWidget(m_unitLabel);
    tv->addLayout(row);
    m_slider = new QSlider(Qt::Horizontal);
    m_slider->setRange(-1000, 1000);
    tv->addWidget(m_slider);
    root->addWidget(tgtBox);

    // ---- 快捷 ----
    auto *qBox = new QGroupBox(tr("快捷操作"));
    auto *qv = new QVBoxLayout(qBox);
    auto *dirRow = new QHBoxLayout;
    auto *fwd = new QPushButton(tr("正转"));
    auto *rev = new QPushButton(tr("反转"));
    auto *stp = new QPushButton(tr("停止"));
    dirRow->addWidget(fwd); dirRow->addWidget(rev); dirRow->addWidget(stp);
    qv->addLayout(dirRow);

    auto *aRow = new QHBoxLayout;
    m_gotoAngle = new QDoubleSpinBox;
    m_gotoAngle->setRange(-36000, 36000);
    m_gotoAngle->setSuffix(QStringLiteral(" °"));
    auto *goAngle = new QPushButton(tr("转到角度"));
    aRow->addWidget(m_gotoAngle, 1);
    aRow->addWidget(goAngle);
    qv->addLayout(aRow);

    auto *sRow = new QHBoxLayout;
    m_gotoRpm = new QDoubleSpinBox;
    m_gotoRpm->setRange(-100000, 100000);
    m_gotoRpm->setValue(300);
    m_gotoRpm->setSuffix(QStringLiteral(" rpm"));
    auto *goRpm = new QPushButton(tr("按转速旋转"));
    sRow->addWidget(m_gotoRpm, 1);
    sRow->addWidget(goRpm);
    qv->addLayout(sRow);

    root->addWidget(qBox);
    root->addStretch();

    // ---- 信号 ----
    connect(m_modeGroup, &QButtonGroup::idClicked, this,
            [this](int id) { setModeInternal((quint8)id, true); });

    connect(m_enableBtn, &QPushButton::toggled, this, [this](bool on) {
        m_enabled = on;
        m_enableBtn->setText(on ? tr("失能驱动器") : tr("使能驱动器"));
        emit enableRequested(on);
    });

    connect(estop, &QPushButton::clicked, this, [this]() {
        emit stopRequested();
        QSignalBlocker b1(m_enableBtn);
        m_enabled = false;
        m_enableBtn->setChecked(false);
        m_enableBtn->setText(tr("使能驱动器"));
        setModeInternal(FL_MODE_IDLE, false);
        m_modeGroup->button(FL_MODE_IDLE)->setChecked(true);
    });

    connect(m_spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double v) {
        QSignalBlocker b(m_slider);
        double f = (m_targetMax > m_targetMin) ? (v - m_targetMin) / (m_targetMax - m_targetMin) : 0.5;
        m_slider->setValue(int((f * 2 - 1) * 1000));
        emit targetRequested((float)toSI(v));
    });
    connect(m_slider, &QSlider::valueChanged, this, [this](int sv) {
        double f = (sv / 1000.0 + 1) / 2.0;
        double v = m_targetMin + f * (m_targetMax - m_targetMin);
        QSignalBlocker b(m_spin);
        m_spin->setValue(v);
        emit targetRequested((float)toSI(v));
    });

    connect(fwd, &QPushButton::clicked, this, [this]() {
        setModeInternal(FL_MODE_VELOCITY, true);
        double v = qAbs(m_spin->value()); if (v < 1) v = m_defaultSpeedRpm;
        setTargetValue(v, true);
    });
    connect(rev, &QPushButton::clicked, this, [this]() {
        setModeInternal(FL_MODE_VELOCITY, true);
        double v = qAbs(m_spin->value()); if (v < 1) v = m_defaultSpeedRpm;
        setTargetValue(-v, true);
    });
    connect(stp, &QPushButton::clicked, this, [this]() { setTargetValue(0, true); });

    connect(goAngle, &QPushButton::clicked, this, [this]() {
        setModeInternal(FL_MODE_POSITION, true);
        setTargetValue(m_gotoAngle->value(), true);
    });
    connect(goRpm, &QPushButton::clicked, this, [this]() {
        setModeInternal(FL_MODE_VELOCITY, true);
        setTargetValue(m_gotoRpm->value(), true);
    });

    setModeInternal(FL_MODE_IDLE, false);
}

void ControlPanel::setLimits(double velLimitRads, double currentLimit)
{
    m_velLimitRads = velLimitRads > 1 ? velLimitRads : 200.0;
    m_currentLimit = currentLimit > 0.1 ? currentLimit : 12.0;
    reconfigureTargetUi();
}

void ControlPanel::setEnabledState(bool on)
{
    if (m_enabled == on) return;
    m_enabled = on;
    QSignalBlocker b(m_enableBtn);
    m_enableBtn->setChecked(on);
    m_enableBtn->setText(on ? tr("失能驱动器") : tr("使能驱动器"));
}

void ControlPanel::reflectMode(quint8 mode)
{
    if (mode == m_mode) return;
    setModeInternal(mode, false);
    m_modeGroup->button(mode)->setChecked(true);
}

void ControlPanel::setModeInternal(quint8 mode, bool emitSignal)
{
    m_mode = mode;
    if (auto *b = m_modeGroup->button(mode)) {
        QSignalBlocker blk(m_modeGroup);
        b->setChecked(true);
    }
    reconfigureTargetUi();
    if (emitSignal) emit modeRequested(mode);
}

void ControlPanel::reconfigureTargetUi()
{
    const double rpmMax = foc::radsToRpm(m_velLimitRads);
    bool enableTarget = true;
    switch (m_mode) {
    case FL_MODE_VELOCITY:
        m_targetMin = -rpmMax; m_targetMax = rpmMax;
        m_unitLabel->setText(tr("rpm")); m_spin->setDecimals(0);
        break;
    case FL_MODE_POSITION:
        m_targetMin = -360; m_targetMax = 360;
        m_unitLabel->setText(tr("°")); m_spin->setDecimals(1);
        break;
    case FL_MODE_TORQUE:
        m_targetMin = -m_currentLimit; m_targetMax = m_currentLimit;
        m_unitLabel->setText(tr("A")); m_spin->setDecimals(2);
        break;
    default: // IDLE
        m_targetMin = -1; m_targetMax = 1; enableTarget = false;
        m_unitLabel->setText(QStringLiteral("—"));
        break;
    }
    m_spin->setRange(m_targetMin * 10, m_targetMax * 10);  // 允许手动超量程些许
    m_spin->setEnabled(enableTarget);
    m_slider->setEnabled(enableTarget);
    QSignalBlocker b1(m_spin), b2(m_slider);
    m_spin->setValue(0);
    m_slider->setValue(0);
}

void ControlPanel::setTargetValue(double uiValue, bool emitSignal)
{
    uiValue = qBound(m_spin->minimum(), uiValue, m_spin->maximum());
    {
        QSignalBlocker b1(m_spin), b2(m_slider);
        m_spin->setValue(uiValue);
        double f = (m_targetMax > m_targetMin)
                       ? (uiValue - m_targetMin) / (m_targetMax - m_targetMin) : 0.5;
        m_slider->setValue(int((f * 2 - 1) * 1000));
    }
    if (emitSignal) emit targetRequested((float)toSI(uiValue));
}

double ControlPanel::toSI(double uiValue) const
{
    switch (m_mode) {
    case FL_MODE_VELOCITY: return foc::rpmToRads(uiValue);
    case FL_MODE_POSITION: return foc::degToRad(uiValue);
    case FL_MODE_TORQUE:   return uiValue;
    default:               return 0.0;
    }
}
