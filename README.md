# PerfMonitor

> 「因为全都是我的血汗。」
>
> —— 这篇 README 是照余兴（微信昵称「偶数个」）的聊天记录提炼出来的口吻写的，不是她本人。

嗯……先说清楚这是个什么东西：一个 Windows 上给 **AMD Ryzen** 用的性能监视器。

打开就在记录。按 **Start** 才开始记一份报告，按 **Stop** 它自己存好，存到「报告」里。

## 能看什么

| 看什么 | 从哪儿来 |
|---|---|
| IPC、L3 缺失率、分核心占用、CPU 有效频率 | AMD uProf PMU |
| 内存带宽（GB/s）、分支预测失误（‰） | AMD uProf |
| 帧时间 | DXGI ETW（先选目标进程） |
| 功耗 | PDH RAPL Package |
| 温度（含每 CCD） | 自己读 SMN 0x00059800 |
| VID 电压 | 自己读 SMN SVI2 遥测 |

monitor 页默认只有 6 张卡：IPC、L3 缺失率、分核心占用、温度、内存带宽、分支预测失误。
其余的（帧时间、有效频率、功耗、VID）点左下角「选择监控指标」勾上就行，它记在 cards.txt 里，下次还在。

报告页：左边是历史报告（能滚、能搜、能收藏、能筛选、能批量删），右边是这一份的 KPI、3×3 指标卡和结论。点任意一张卡进去看这一项的时间序列——鼠标移上去有十字线和读数。
「分核占用」再点一层是每个核心的小卡片，再点某个核心才是它自己的曲线。总览里只画六核平均。

报告页头部：「对比」两份报告（Δ 表格）、「导出」CSV、「删除」、重播动效。

## 温度 / 电压是怎么来的

不是估的。用户态直接读 AMD SMN 寄存器：

- 温度：`0x00059800`，`((v >> 21) & 0x7FF) × 0.125`；bit19 置位或 bits[17:16]==3 时再减 49 °C（同 Linux k10temp）
- 每 CCD：`0x00059800 + ccd_offset + 4·i`，bit11 有效，`(v & 0x7FF) × 0.125 − 49`
- VID：`0x0005A010`，`code = (raw >> 16) & 0xFF`，`V = 1.550 − 0.00625 × code`（同 LibreHardwareMonitor）
- 走法：inpoutx64 驱动把 MMCONFIG 物理内存映射进来 → PCI 配置空间 D0F0 的 `0x60` 写 SMN 地址、`0x64` 读数据

Zen4 高型号和 Zen5（9900X3D 之类）用的是 SVI3，不是 SVI2，所以那里 VID 显示不可用——不知道的就写不知道，不硬编。

本机（3500X）实测大概是这样：

```
IPC 0.943   L3 缺失率 29.36%   有效频率 3928 MHz   功耗 37.4 W
温度 58.2 °C（avg 58.7 / p99 59.8 / max 60.0 · CCD1 56.5）
VID 1.394 V   内存带宽 14.61 GB/s   分支预测失误 6.17 ‰
```

## 装

跑 `PerfMonitor-Setup.exe`（要一次管理员权限），装到 `%LOCALAPPDATA%\Programs\PerfMonitor\`，自带 `inpoutx64` 驱动和 DLL，建快捷方式。卸载只删它自己建的东西。

**只有一个外部依赖：AMD uProf。** 它是 AMD 的闭源软件，我们不能打包。没装的话程序也能开，只是没有 IPC / L3 / 分核心占用 / 内存带宽 / 分支预测失误。

## 给 Agent 的安装 / 启用指南

如果别人把仓库地址发给你，照这个顺序做：

1. **确认机器**：Windows 10/11 x64 + AMD Ryzen。
2. **装 AMD uProf**（官方下载：https://www.amd.com/en/developer/uprof.html ；搜 AMDuProf 也行）。装完确认：
   - `C:\Program Files\AMD\AMDuProf\bin\AMDuProfPcm.exe` 存在
   - `C:\Program Files\AMD\AMDuProf\bin\Data\Config\0x<家族>_0x*.conf` 存在
   - 服务 `AMDProfilerLoadService` 在跑（`sc query AMDProfilerLoadService`）
3. **装 PerfMonitor**：运行 `PerfMonitor-Setup.exe`（会弹 UAC，选是）。它会装到 `%LOCALAPPDATA%\Programs\PerfMonitor\`，注册并启动 `inpoutx64` 驱动服务。
4. **启动并确认 uProf 被认到**：
   - 打开 PerfMonitor → 点左侧「处理器」→ 看「uProf 引擎: 已检测到 ✓」。没认到就点「选择 AMDuProfPcm.exe…」指到第 2 步那个 exe。
   - 配置自动按 CPUID 的 family/model 去 `Data\Config` 里按范围匹配（7950X→`0x19_0x6.conf`，9900X3D→`0x1a_0x4.conf`，3500X 用同家族放宽）。处理器页「uProf 配置」也能手选（只列同家族那几份），选了会写 `%LOCALAPPDATA%\PerfMonitor\uprof_conf.txt`。
5. **验证采集**：看 `%LOCALAPPDATA%\PerfMonitor\app.log`，出现 `drain: N samples (… cores=N …)` 就对了；监控页数字开始动。
6. **排错**
   - 日志里出现 `Configuration incompatible with platform. Model out of range` → 删掉 `%LOCALAPPDATA%\PerfMonitor\uprof_conf.txt` 重开（说明手选错了不匹配的配置）。
   - 温度/VID 显示不可用 → `sc query inpoutx64` 看驱动在不在跑；重装一次 Setup 即可。
   - 没有 uProf → 只有频率、功耗、温度、VID 和备用核心占用；其它指标空着是正常的。
7. **数据在哪**：`%LOCALAPPDATA%\PerfMonitor\`（`app.log`、`reports\report_*.txt`、`cards.txt`、`cores.txt`、`favorites.txt`、`uprof_path.txt`、`uprof_conf.txt`、`onboarded.flag`）。本程序不联网。

## 构建

Visual Studio Build Tools（MSVC x64）+ Windows SDK：

```bat
build.bat            :: 输出 build\PerfMonitor.exe（vswhere 找 vcvars）
```

源码：`src\main.cpp`（UI/报告/引导）、`uprof.*`（uProf 采集与 CSV 解析）、`frames.*`（DXGI ETW 帧时间）、`sysmon.*`（PDH + SMN 温度/VID）、`installer\`（安装器）、`docs\`（截图、PPT、介绍视频）。

## 还没做的

都在 `TODO.md` 里。不知道的就写不知道，不烂尾。

## 许可

MIT，见 [LICENSE](LICENSE)；第三方致谢见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
