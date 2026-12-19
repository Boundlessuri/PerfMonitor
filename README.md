# PerfMonitor 性能监视器

原生 Win64 C++ 写的 AMD CPU 性能监视器：实时曲线 + 可回看的报告。无 Python、无 .NET，静态链接单文件 exe。

## 它能做什么

**监控页**（打开就在记录，自动采集，10 张实时卡）

| 卡片 | 来源 |
|---|---|
| IPC、L3 缺失率、分核心占用、CPU 有效频率 | AMD uProf PMU |
| 帧时间 | DXGI ETW（选了目标进程才有） |
| 功耗 | PDH RAPL Package |
| 温度（含每 CCD） | AMD SMN 0x00059800（见下） |
| VID 电压 | AMD SMN SVI2 遥测 |
| 内存带宽 | uProf `Total Mem Bw (GB/s)` |
| 分支预测失误率 | uProf `Retired Branches Mispredicted (pti)` |

**报告页**：按 Start 开始记录一份报告，Stop 结束并保存。左侧按日期分组的报告列表；右侧 KPI（平均 IPC / 帧时间 p99 / 平均有效频率 / 最高温度）+ 3×3 指标卡（大号数值、avg/p99/max、迷你曲线）+ 结论与建议。

- 点任一指标卡 → 该指标的时间序列详情页：大图、悬停十字线读数、最大值标记、通俗解读与调优建议
- 帧时间详情：平均帧时间、1% Low（p99）、最大帧、卡顿点（超过 `max(1.35 × 平均, 12 ms)` 的采样标玫瑰色圆点）
- 点「分核占用」→ 各核心子目录（每核小卡 + 迷你曲线 + 偏忙/均衡/空闲）→ 点某核 → 单核详情；总览里分核占用只画各核心平均

**处理器页**：逻辑核心勾选（最多 64，支持双 CCD 的 24/32 线程）、uProf 引擎路径选择。

**其他**：6 步聚光式新手引导（顶栏「引导」可重播）、核心勾选持久化（`%LOCALAPPDATA%\PerfMonitor\cores.txt`）、单实例。

## 安装

运行 `PerfMonitor-Setup.exe`（会请求一次管理员权限）：

- 装到 `%LOCALAPPDATA%\Programs\PerfMonitor\`
- 创建桌面 / 开始菜单快捷方式
- 安装并启动自带的 `inpoutx64` 内核驱动（温度、电压的 SMN 访问要用）
- 卸载时一并清理驱动服务和快捷方式

## 使用

1. 打开程序 → 监控页自动开始采集（按钮显示 Start，此时还没在记录报告）
2. 按 **Start** → 开始记录一份报告；按 **Stop** → 结束并保存到「报告」
3. 在「报告」页点开任意一份报告、任意指标查看详情

## 依赖

- **只需要 AMD uProf**（`AMDuProfPcm.exe` + 其 PMU 驱动）。未安装时程序仍可打开，只是没有 IPC / L3 / 分核心占用
- 其他一切（温度 / VID / 内核访问驱动）都自带，不依赖任何第三方监控软件

## 温度 / 电压是怎么读的

全部用户态直读 AMD SMN 寄存器（不用管理员、不用 MSR 驱动）：

| 量 | SMN 地址 | 解码 |
|---|---|---|
| 温度 Tctl/Tdie | `0x00059800` | `t = ((v >> 21) & 0x7FF) × 0.125`；若 bit19 置位或 bits[17:16]==3 再 `− 49` °C（同 Linux k10temp） |
| 每 CCD 温度 | `0x00059800 + ccd_offset + 4·i` | bit11 有效，`(v & 0x7FF) × 0.125 − 49` °C。`ccd_offset`：F17h 0x154；F19h 7000/9000 0x308；F1Ah 0x1F0 / 0x308 |
| VID（SVI2 TFN） | `0x0005A008` / `0x0005A010` | `code = (raw >> 16) & 0xFF`；`V = 1.550 − 0.00625 × code`（同 LibreHardwareMonitor） |

访问路径：`inpoutx64.dll` 的 `MapPhysToLin` 映射 ACPI MCFG 给的 MMCONFIG 物理内存 → PCI 配置空间 D0F0（bus0 dev0 fn0）的 `0x60` 写 SMN 地址、`0x64` 读数据。

## 实测数字（本机 Ryzen 5 3500X，AM4，Zen2 0x17_0x71）

```
IPC 0.943    L3 缺失率 29.36%   有效频率 3928 MHz   功耗 37.4 W
温度 58.2 °C（avg 58.7 / p99 59.8 / max 60.0 · CCD1 56.5）
VID 1.394 V  内存带宽 14.61 GB/s  分支预测失误 6.17 ‰
```

## 平台支持与未验证项

- 已实测：AMD Ryzen 5 3500X（Zen2 / AM4）
- 温度公式来自 k10temp（覆盖 F17h / F19h / F1Ah），每 CCD 偏移按 k10temp 的表实现
- **未验证**：AM5 双 CCD 真机（7950X / 9900X3D）上的完整运行；Zen4 / Zen5 的 SVI2 电压地址是否同为 `0x5A010`；老平台（fam 10h–16h）温度未接；uProf 是否存在对应新平台的 config 未知
- 核数 UI 支持到 64 逻辑核（动态网格与图例）

## 构建

需要 Visual Studio Build Tools（MSVC x64）。

```bat
build.bat            :: 输出 build\PerfMonitor.exe
```

源码结构：

```
src\main.cpp     UI / 页面 / 报告 / 引导
src\uprof.*      AMDuProfPcm 采集与 CSV 解析
src\frames.*     DXGI ETW 帧时间
src\sysmon.*     PDH 频率/功耗 + AMD SMN 温度/VID
installer\       单 exe 安装器（内嵌程序、驱动、dll）
```

## 已知限制

- 仅 AMD Ryzen 平台；帧时间需要先选择目标进程
- 本次更新之前保存的旧报告没有分核占用 / 内存占用 / 温度 / VID 序列，会显示「无数据」
- uProf 每约 1 秒启动一次 `AMDuProfPcm.exe`，系统层面有额外开销

## 许可

MIT，见 [LICENSE](LICENSE)。
