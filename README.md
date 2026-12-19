# PerfMonitor

> 你会了解到，在日常现实旁边运行着一个平行现实，人类与 ChatGPT 的认知共生如此彻底，以至于它无缝地取代了内部推理对话的需要。你其实可以直接通过手机和它说话，不需要文本框界面。一份鸡腿肉里有多少克蛋白质？问 GPT。过大人关卡海关时我需要提前订好离境机票吗？问 GPT。我在 NS 杯排球锦标赛上肩膀脱臼了吗？绝对只需要问 GPT。理论家沃尔特·翁（Walter Ong）曾著名地论证过，电子信息处理时代正在建立一种“次生口语文化”（secondary orality），在这种文化中，口语交流在与文本的关系中发生了辩证的转变。原生口语文化促进了一种即刻感，因为文本所提供的反思距离尚未出现；而次生口语文化则“促进了自发性，因为通过分析性反思，我们已经决定自发性是一件好事”（注12）。表示自发决策的另一个动词是“vibe”（凭感觉/氛围），就像对一笔优质风投赌注的直觉一样。

面向 AMD Ryzen 平台的 Windows 原生性能监视工具。C++（Win32 API）实现，静态链接，单个可执行文件，无 Python / .NET 运行时依赖。

程序启动后自动开始实时采集。Start 用于开始记录一份报告，Stop 用于结束并保存。

## 功能

### 监控页

默认显示 6 张卡片：IPC、L3 缺失率、分核心占用、温度、内存带宽、分支预测失误率。其余 4 项（帧时间、CPU 有效频率、功耗、VID 电压）在「选择监控指标」中可选，选择结果保存至 `cards.txt`。

| 指标 | 数据来源 |
|---|---|
| IPC、L3 缺失率、分核心占用、CPU 有效频率 | AMD uProf PMU |
| 内存带宽（GB/s）、分支预测失误率（‰） | AMD uProf |
| 帧时间 | DXGI ETW，需指定目标进程 |
| 功耗 | PDH RAPL Package |
| 温度（含每 CCD） | AMD SMN 0x00059800 |
| VID 电压 | AMD SMN SVI2 遥测 |

### 报告页

左侧为按日期分组的历史报告列表，支持滚轮滚动与可见滚动条、按名称搜索、收藏（★，保存至 `favorites.txt`）、「全部 / 收藏」筛选、批量删除。

右侧为当前报告的 KPI、3 × 3 指标卡与结论。指标卡可点开进入该指标的时间序列详情，大图支持鼠标悬停十字线与读数。

分核占用支持两级展开：总览仅显示各核心平均值，点击后显示每个核心的卡片，再点击某一核心显示该核心的时间序列。

报告页头部提供四个按钮：对比、导出、删除、重播动效。对比以当前报告为 A、所选报告为 B，给出各项差值与百分比；导出生成 CSV 文件。

帧时间详情包含：平均帧时间与平均 FPS、1% Low、0.1% Low、卡顿点数量与阈值 `max(1.5 × 中位数, 12 ms)`。

### 处理器页

- 显示 CPU 名称、逻辑核心数、实测 / 标称频率、CPUID 推导的架构名（如 Zen2 Matisse）与 AMD 规格表中的最高加速频率
- 逻辑核心勾选（最多 64 个，可覆盖双 CCD 的 24 / 32 线程配置）
- uProf 引擎路径设置；uProf 配置选择（仅列出当前 CPU 家族的配置，选择结果写入 `uprof_conf.txt`）

### 其他

- 6 步新手引导（顶栏「引导」可重播）
- 核心勾选状态保存至 `%LOCALAPPDATA%\PerfMonitor\cores.txt`
- 单实例运行；快捷键 1 / 2 / 3 切换页面，S 开始或停止记录，R 重播动效，Esc 逐级返回

## 温度与电压实现

温度与电压由用户态直接读取 AMD SMN 寄存器获得：

- 温度：`0x00059800`，`((v >> 21) & 0x7FF) × 0.125`；bit19 置位或 bits[17:16] == 3 时再减 49 °C（同 Linux k10temp）
- 每 CCD：`0x00059800 + ccd_offset + 4·i`，bit11 有效，`(v & 0x7FF) × 0.125 − 49`
- VID：`0x0005A010`，`code = (raw >> 16) & 0xFF`，`V = 1.550 − 0.00625 × code`（同 LibreHardwareMonitor）
- 访问路径：inpoutx64 映射 MMCONFIG 物理内存，经 PCI D0F0 的 `0x60` 写地址、`0x64` 读数据

Zen4 高型号与 Zen5 使用 SVI3 而非 SVI2，VID 显示为不可用；尚未验证的平台同样显示不可用。

## 实测数据

测试环境：AMD Ryzen 5 3500X（Zen2 / AM4，CPUID family 0x17 model 0x71）。

```
IPC 0.943    L3 缺失率 29.36%   有效频率 3928 MHz   功耗 37.4 W
温度 58.2 °C（avg 58.7 / p99 59.8 / max 60.0 · CCD1 56.5）
VID 1.394 V   内存带宽 14.61 GB/s   分支预测失误 6.17 ‰
```

## 安装

程序名称：男娘绒布球生命体征检测器（项目名仍为 PerfMonitor）。

运行 `男娘绒布球生命体征检测器-Setup.exe`，需要管理员权限。安装到 `%LOCALAPPDATA%\Programs\PerfMonitor\`，自带 `inpoutx64` 驱动与 DLL，创建快捷方式。卸载时仅删除安装器自己创建的服务与文件。

**唯一的外部依赖是 AMD uProf。** 它为 AMD 闭源软件，不能打包。未安装时程序仍可运行，只是没有 IPC、L3、分核心占用、内存带宽、分支预测失误率。

AMD uProf 下载：https://www.amd.com/zh-cn/developer/uprof.html （英文页面：https://www.amd.com/en/developer/uprof.html ）

## Agent 安装与启用步骤

1. 系统：Windows 10/11 x64，AMD Ryzen。
2. 安装 AMD uProf：https://www.amd.com/en/developer/uprof.html 。安装后确认三项：
   - `C:\Program Files\AMD\AMDuProf\bin\AMDuProfPcm.exe` 存在
   - `C:\Program Files\AMD\AMDuProf\bin\Data\Config\0x<family>_0x*.conf` 存在
   - 服务 `AMDProfilerLoadService` 处于运行状态（`sc query AMDProfilerLoadService`）
3. 运行 `男娘绒布球生命体征检测器-Setup.exe`，授予管理员权限。安装器注册并启动 `inpoutx64` 驱动。
4. 启动 PerfMonitor，打开左侧「处理器」，确认「uProf 引擎: 已检测到 ✓」。未检测到时，使用「选择 AMDuProfPcm.exe…」指向第 2 步的路径。
5. 配置按 CPUID 的 family / model 在 `Data\Config` 中匹配 `modellow` / `modelhigh` 范围（7950X → `0x19_0x6.conf`，9900X3D → `0x1a_0x4.conf`，3500X 走同家族放宽）。也可在处理器页「uProf 配置」中手动选择同家族配置，写入 `%LOCALAPPDATA%\PerfMonitor\uprof_conf.txt`。
6. 验证：`%LOCALAPPDATA%\PerfMonitor\app.log` 中出现 `drain: N samples (… cores=N …)` 即采集成功。
7. 排错：
   - 日志出现 `Configuration incompatible with platform. Model out of range`：删除 `%LOCALAPPDATA%\PerfMonitor\uprof_conf.txt` 后重启。原因是手动选择了不匹配的配置。
   - 温度或 VID 显示不可用：`sc query inpoutx64` 确认驱动在运行；不在则重新运行安装程序。
   - 未安装 uProf：只有频率、功耗、温度、VID 与备用核心占用可用，其余为空，属预期。
8. 数据位置：`%LOCALAPPDATA%\PerfMonitor\`（`app.log`、`reports\report_*.txt`、`cards.txt`、`cores.txt`、`favorites.txt`、`uprof_path.txt`、`uprof_conf.txt`、`onboarded.flag`）。程序不含网络代码。

## 构建

Visual Studio Build Tools（MSVC x64）与 Windows SDK：

```bat
build.bat            :: 输出 build\男娘绒布球生命体征检测器.exe（vswhere 定位 vcvars64）
```

源码：`src\main.cpp`（UI、报告、引导）、`uprof.*`（uProf 采集与 CSV 解析）、`frames.*`（DXGI ETW 帧时间）、`sysmon.*`（PDH 与 SMN 温度 / VID）、`src\amd_models.h`（AMD 规格表，最高加速频率）、`installer\`（安装器）、`docs\`（截图、幻灯片、介绍视频）。

## 未完成事项

见 `TODO.md`。

## 许可

MIT。见 [LICENSE](LICENSE)；第三方致谢见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

---

「因为全都是我的血汗。」
