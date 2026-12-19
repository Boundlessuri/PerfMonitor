# PerfMonitor 性能监视器

原生 Win64 C++ 性能监测工具：实时曲线 + 历史报告，读取 AMD CPU 的 PMU / 温度 / 电压。无 Python、无 .NET，MSVC 静态链接单文件 exe。

![License](https://img.shields.io/badge/license-MIT-blue.svg)

## 功能

- **监控页**（常开，自动采集）：IPC、L3 缺失率、分核心占用、帧时间、CPU 有效频率、功耗、温度、VID 电压 —— 每张卡片大号数值 + avg/p99/max + 滚动曲线
- **报告页**：点 Start 开始记录、Stop 结束并保存；左侧按日期分组的报告列表，右侧 KPI + 3×3 指标卡（带迷你曲线）+ 结论与建议；点击任一指标可进入该项的时间序列详情（含 Frame Time）
- **处理器页**：逻辑核心勾选（最多 64，支持双 CCD 的 24/32 线程）、uProf 引擎路径选择
- **温度 / 电压**：用户态直读 AMD SMN 寄存器
  - 温度：`0x00059800` THM_TCON_CUR_TMP，`(v>>21)*0.125`，bit19 或 TJ_SEL==3 时 −49 °C（同 Linux k10temp）
  - 电压：SVI2 TFN 遥测 `0x0005A008/0x0005A010`，`1.550 − 0.00625·code`（同 LibreHardwareMonitor）
- **新手引导**：6 步聚光式教程；顶栏「引导」可重播
- 处理器/核心勾选状态持久化到 `%LOCALAPPDATA%\PerfMonitor\cores.txt`
- 单实例、可开机自启（`--autostart`）

## 依赖

| 依赖 | 说明 |
|---|---|
| **AMD uProf** | 提供 `AMDuProfPcm.exe` 与 PMU 驱动；IPC / L3 / 分核心占用 / 有效频率依赖它。未安装时其余指标（频率、功耗、温度、VID）仍可用 |
| `inpoutx64` 内核驱动 | 安装器自带（`inpoutx64.sys` + `inpoutx64.dll`），安装时自动注册并启动，用于映射 MMCONFIG 以访问 SMN。仅 AMD 平台需要 |
| Windows 10/11 x64 | |

## 安装 / 构建

- 安装包：`PerfMonitor-Setup.exe`（会请求管理员权限安装驱动服务与快捷方式，卸载会自动清理）
- 构建（需要 Visual Studio Build Tools，x64）：

```bat
build.bat            :: 输出 build\PerfMonitor.exe
```

源码结构：

```
src\main.cpp     UI / 页面 / 引导 / 报告
src\uprof.*      AMDuProfPcm 采集与 CSV 解析
src\frames.*     DXGI ETW 帧时间
src\sysmon.*     PDH 频率/功耗 + AMD SMN 温度/VID
installer\       单 exe 安装器（内嵌程序、驱动、dll）
```

## 许可

MIT，见 [LICENSE](LICENSE)。
