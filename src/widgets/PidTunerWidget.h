// PidTunerWidget.h -- PID 调参: 三环参数编辑/应用, 方案存取, 阶跃响应测试
#pragma once

#include <QWidget>
#include "core/Types.h"
#include "core/StepAnalyzer.h"

class QDoubleSpinBox;
class QLabel;

class PidTunerWidget : public QWidget
{
    Q_OBJECT
public:
    explicit PidTunerWidget(QWidget *parent = nullptr);

    void setParams(const fl_params_t &p);         // 用回传参数回填
    void setStepMetrics(const StepMetrics &m);    // 显示阶跃测试结果
    void setStepRunning(bool running);
    void setStepStopped();                        // 阶跃测试被"停止"按钮中止

signals:
    void pidChanged(quint8 loop, const fl_pid_t &pid);
    void requestParamsRequested();
    void stepTestRequested(float velocityRpm);
    void stepStopRequested();                     // 阶跃测试区"停止": 停机(等同急停)

private:
    fl_pid_t gather(int loop) const;
    void applyLoop(int loop);

    QDoubleSpinBox *m_kp[FL_LOOP_COUNT]{};
    QDoubleSpinBox *m_ki[FL_LOOP_COUNT]{};
    QDoubleSpinBox *m_kd[FL_LOOP_COUNT]{};
    QDoubleSpinBox *m_out[FL_LOOP_COUNT]{};
    QDoubleSpinBox *m_int[FL_LOOP_COUNT]{};

    QDoubleSpinBox *m_stepRpm = nullptr;
    QLabel *m_stepResult = nullptr;
};
