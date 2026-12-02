// ControlPanel.h -- 电机控制: 模式/使能/急停/正反转/停止/转到角度/按转速旋转/目标
#pragma once

#include <QWidget>
#include "core/Types.h"

class QButtonGroup;
class QPushButton;
class QSlider;
class QDoubleSpinBox;
class QLabel;

class ControlPanel : public QWidget
{
    Q_OBJECT
public:
    explicit ControlPanel(QWidget *parent = nullptr);

    // 由参数回传设定量程
    void setLimits(double velLimitRads, double currentLimit);
    void setEnabledState(bool on);   // 由遥测标志回填使能态
    void reflectMode(quint8 mode);   // 外部(如演示/其它客户端)改模式时回填显示, 不回发命令

signals:
    void modeRequested(quint8 mode);
    void enableRequested(bool on);
    void stopRequested();
    void targetRequested(float siValue);   // SI: rad/s 或 rad 或 A, 视当前模式

private:
    void setModeInternal(quint8 mode, bool emitSignal);
    void reconfigureTargetUi();
    void setTargetValue(double uiValue, bool emitSignal);
    double toSI(double uiValue) const;

    QButtonGroup *m_modeGroup = nullptr;
    QPushButton  *m_enableBtn = nullptr;
    QSlider      *m_slider = nullptr;
    QDoubleSpinBox *m_spin = nullptr;
    QLabel       *m_unitLabel = nullptr;
    QDoubleSpinBox *m_gotoAngle = nullptr;
    QDoubleSpinBox *m_gotoRpm = nullptr;

    quint8 m_mode = FL_MODE_IDLE;
    double m_velLimitRads = 200.0;   // ~1910 rpm
    double m_currentLimit = 12.0;
    double m_targetMin = -100, m_targetMax = 100;
    double m_defaultSpeedRpm = 300;
    bool m_enabled = false;
};
