// Theme.h -- 深色霓虹主题: 统一配色常量 + 全局样式
#pragma once

#include <QColor>

class QApplication;

namespace theme {

// 统一配色 (供样式表与自绘控件共用, 保证整体一致)
inline const QColor bg0   {0x0b, 0x0f, 0x17}; // 窗口底
inline const QColor bg1   {0x14, 0x1a, 0x26}; // 面板
inline const QColor bg2   {0x1d, 0x25, 0x34}; // 输入/凹槽
inline const QColor grid  {0x24, 0x2e, 0x40}; // 网格线
inline const QColor fg    {0xd6, 0xde, 0xee}; // 主文字
inline const QColor muted {0x88, 0x93, 0xa8}; // 次要文字

inline const QColor cyan    {0x22, 0xd3, 0xee}; // 主强调
inline const QColor green   {0x2b, 0xd4, 0x7a}; // q轴/正常/已连接
inline const QColor amber   {0xf0, 0xb0, 0x20}; // 警告
inline const QColor red     {0xef, 0x47, 0x57}; // d轴/故障/急停
inline const QColor magenta {0xb9, 0x80, 0xff}; // 事件/辅助
inline const QColor blue    {0x4d, 0x9a, 0xff}; // 辅助曲线

void apply(QApplication *app);

} // namespace theme
