# PerfMonitor 性能监视器

面向 AMD Ryzen 平台的 Windows 原生性能监视工具，提供实时曲线与可回看的历史报告。采用 C++（Win32 API）实现，静态链接，单个可执行文件，无 Python / .NET 运行时依赖。

## 功能

### 监控页

程序启动后自动开始采集（按钮显示 Start，此时不记录报告），以 5 × 2 卡片展示 10 项实时指标：

| 指标 | 数据来源 |
|---|---|
| IPC、L3 缺失率、分核心占用、CPU 有效频率 | AMD uProf PMU |
| 帧时间 | DXGI ETW（需选择目标进程） |
| 功耗 | PDH RAPL Package |
| 温度（含每 CCD） | AMD SMN 0x00059800 |
| VID 电压 | AMD SMN SVI2 遥测 |
| 内存带宽 | uProf `Total Mem Bw (GB/s)` |
| 分支预测失误率 | uProf `Retired Branches Mispredicted (pti)` |

### 报告页

按 Start 开始记录一份报告，按 Stop 结束并保存。界面由三部分组成：

- 左侧：按日期分组的历史报告列表
- 右侧顶部：概览 KPI（平均 IPC、帧时间 p99、平均有效频率、最高温度）
- 右侧主体：3 × 3 指标卡（当前值、avg / p99 / max、迷你曲线）与结论、建议

支持逐级下钻：

- 点击任一指标卡进入指标详情：时间序列大图、悬停十字线读数、最大值标记、统计值与解读文字
- 帧时间详情：平均帧时间、1% Low（p99）、最大帧、样本数；超过 `max(1.35 × 平均值, 12 ms)` 的采样标记为卡顿点
- 点击「分核占用」进入各核心子目录（每核心一张卡片，含状态标签与迷你曲线），再点击某核心进入单核详情；报告总览中的分核占用仅显示各核心平均值

### 处理器页

- 逻辑核心勾选（最多 64 个，可覆盖双 CCD 的 24 / 32 线程配置）
- uProf 引擎路径设置

### 其他

- 6 步新手引导（顶栏「引导」可重播）
- 核心勾选状态持久化至 `%LOCALAPPDATA%\PerfMonitor\cores.txt`
- 单实例运行

## 安装

运行 `PerfMonitor-Setup.exe`，安装过程需管理员权限，将执行以下操作：

- 安装到 `%LOCALAPPDATA%\Programs\PerfMonitor\`
- 创建桌面与开始菜单快捷方式
- 注册并启动内置的 `inpoutx64` 内核驱动（用于 SMN 访问）
- 卸载时移除快捷方式、安装目录及驱动服务

支持静默安装 `/S` 与卸载 `/uninstall`。

## 使用

1. 启动程序，监控页自动开始采集
2. 点击 **Start** 开始记录报告；点击 **Stop** 结束并保存至「报告」
3. 在「报告」页选择报告与指标查看详情

## 依赖

- **AMD uProf**（`AMDuProfPcm.exe` 及 PMU 驱动）：获取 IPC、L3 缺失率、分核心占用、内存带宽等 PMU 指标所必需。未安装时程序仍可运行，但上述指标不可用
- 温度、VID 及内核访问驱动均由安装包内置，无其他第三方依赖

## 传感器读取实现

温度与电压在用户态直接读取 AMD SMN 寄存器：

| 量 | SMN 地址 | 解码 |
|---|---|---|
| 温度 Tctl/Tdie | `0x00059800` | `t = ((v >> 21) & 0x7FF) × 0.125`；若 bit19 置位或 bits[17:16] == 3，则再减 49 °C（与 Linux k10temp 一致） |
| 每 CCD 温度 | `0x00059800 + ccd_offset + 4·i` | bit11 为有效位，`(v & 0x7FF) × 0.125 − 49` °C。`ccd_offset`：F17h 为 0x154；F19h 7000 / 9000 为 0x308；F1Ah 为 0x1F0 / 0x308 |
| VID（SVI2 TFN） | `0x0005A008` / `0x0005A010` | `code = (raw >> 16) & 0xFF`；`V = 1.550 − 0.00625 × code`（与 LibreHardwareMonitor 一致） |

访问路径：通过 `inpoutx64.dll` 的 `MapPhysToLin` 映射 ACPI MCFG 提供的 MMCONFIG 物理内存，再经 PCI 配置空间 D0F0（bus 0、dev 0、fn 0）的 `0x60`（SMN 地址）与 `0x64`（数据）完成读写。

## 实测数据

测试环境：AMD Ryzen 5 3500X（Zen2 / AM4，CPUID family 0x17 model 0x71）。

```
IPC 0.943    L3 缺失率 29.36%   有效频率 3928 MHz   功耗 37.4 W
温度 58.2 °C（avg 58.7 / p99 59.8 / max 60.0 · CCD1 56.5）
VID 1.394 V  内存带宽 14.61 GB/s  分支预测失误 6.17 ‰
```

## 平台支持与未验证项

- 已实测：AMD Ryzen 5 3500X（Zen2 / AM4）
- 温度解码与每 CCD 偏移依据 k10temp 实现，覆盖 F17h / F19h / F1Ah
- 尚未验证：AM5 双 CCD 平台（如 7950X、9900X3D）上的完整运行；Zen4 / Zen5 的 SVI2 电压地址是否同为 `0x5A010`；fam 10h–16h 老平台温度未接入；uProf 是否提供对应新平台的配置文件未知
- 核心数界面支持至 64 个逻辑核心（动态网格与图例）

## 构建

需要 Visual Studio Build Tools（MSVC x64）：

```bat
build.bat            :: 输出 build\PerfMonitor.exe
```

源码结构：

```
src\main.cpp     UI / 页面 / 报告 / 引导
src\uprof.*      AMDuProfPcm 采集与 CSV 解析
src\frames.*     DXGI ETW 帧时间
src\sysmon.*     PDH 频率 / 功耗 + AMD SMN 温度 / VID
installer\       单文件安装器（内嵌程序、驱动、DLL）
```

## 已知限制

- 仅支持 AMD Ryzen 平台；帧时间需先选择目标进程
- 旧版本保存的报告不包含分核占用、内存占用、温度、VID 序列，对应卡片显示「无数据」
- uProf 约每秒启动一次 `AMDuProfPcm.exe`，会带来额外的系统开销

## 许可

MIT，见 [LICENSE](LICENSE)。
