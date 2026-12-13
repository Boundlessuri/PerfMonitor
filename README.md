# CPU Performance Monitor

原生 Win64 性能监测程序，实时绘制 **L3 缺失**、**IPC**、**分核心占用-时间**、**帧时间** 四条曲线。

无 Python 依赖，MSVC 静态链接，单文件 exe。

## 运行位置（重要：规避 SmartScreen）

实测结论：**同一个 exe，放桌面会被 SmartScreen 拦截，放到 `C:\PerfMonitor\` 就能直接运行。**

```
Desktop\...\build\PerfMonitor.exe   → Windows 已保护你的电脑（被拦）
C:\PerfMonitor\PerfMonitor.exe      → 正常启动
```

因此已部署一份到 `C:\PerfMonitor\`，日常用这一份：

```
C:\PerfMonitor\
├── PerfMonitor.exe
└── res\uprof_zen2_0x71.conf
```

`res\` 必须与 exe 同目录，否则采集会报找不到配置文件。

> 曾尝试用自签名证书签名，对 SmartScreen 无效；证书已全部移除，
> 系统里没有留下任何信任锚点。

**关于「Windows 已保护你的电脑」**：已确认两个副本都没有 Mark-of-the-Web，
桌面也没被 OneDrive 重定向，所以拦截来自 Windows 11 的**应用信誉检查**本身。

三种处理方式：

1. 点 **仍要运行**——该决定按文件哈希记忆，**同一个 exe 只需点一次**，
   之后不再弹。只有重新编译（哈希变化）才会再弹。
2. 关闭 SmartScreen 的应用检查（当前用户级，可逆）：
   ```
   HKCU\Software\Microsoft\Windows\CurrentVersion\AppHost
   EnableWebContentEvaluation = 0
   ```
   代价是全系统不再检查下载的应用，属于降低防护。
3. 购买 CA 代码签名证书——唯一能让提示彻底消失且不降低防护的办法。

## 快速开始

运行 `C:\PerfMonitor\PerfMonitor.exe` → 选轮询频率 → 选目标进程 → 点 **Start**。

## 目标进程选择

界面上第二个下拉框选择要跟随的进程（打开下拉时自动刷新当前运行的窗口程序）。
选 **All processes (system-wide)** 则采集全系统。

选中进程后，采集**跟随该进程的生命周期**——进程退出时自动停止并显示 `Stopped (process exited)`。

> **限制**：AMD uProf 在 Windows 上无法把 PMC 计数归属到单个进程。
> 官方帮助原文：`-p, --pid PID — counts stay system-wide, collection ends when they exit`。
> 实测确认：绑定一个空闲进程时，Retired Instructions 仍是 85 亿（系统级量级）。
> 所以「选进程」控制的是采集时间窗口，不是数据归属。

### `-p` 与 `-c` 互斥

uProf 拒绝 `--pid` 与 `-c` 同时使用：

```
ERROR [ARG] 22: Option '--pid' is not supported with '-c'
```

因此程序不用 `-c core=...`，只用 `-A core`。实测 `-A core` 单独使用时依然输出全部
6 个核的区块，只是标签从 `Core-0` 变成 `cpu:0` —— 解析器两种都认。

## 四条曲线的数据来源

| 曲线 | 指标 | 来源 |
|---|---|---|
| L3 Miss Rate | `L3 Miss %`、`Ave L3 Miss Latency` | AMD uProf `AMDuProfPcm.exe` |
| IPC | `IPC (Sys + User)`，各核平均 | 同上 |
| Per-Core Utilization | 每核 `Utilization (%)` | 同上 |
| Frame Time | DXGI 呈现事件间隔 | 内置 ETW 采集 |

## 轮询频率

uProf 把 `-I` 对齐到最慢 PMU 采样周期（本平台 272 ms）的整数倍，
因此下拉框只提供能精确命中的档位：**272 / 544 / 816 / 1088 / 2176 ms**。

每轮采集时长自动取 `max(3s, 间隔×4)`，保证一轮内至少 4 个样本。

## 工作方式

uProf 的 `collect` **只在采集结束时**才写出 `report-timeseries.csv`，
过程中只有二进制 `.pmcdata`。因此程序采用**滚动短周期采集**：

```
round_1 (3s) → 读 CSV → round_2 (3s) → 读 CSV → ...
```

每轮结束立刻解析入图，再无缝启动下一轮。

### 停止时不会强杀 uProf（重要）

uProf 持有 AMD 的 PMU 内核驱动。**中途 `TerminateProcess` 会让驱动停留在占用状态**，
下一轮采集就会失败、界面报「uProf produced no report」。

所以点 Stop 时的行为是：**不再启动新的一轮，等当前轮自然跑完**
（最多等 `轮时长 + 3` 秒），uProf 自己正常退出并释放驱动。
只有超时才兜底强杀。

实测：连续 3 次 Stop→Start，每轮都正常产出数据，零失败。

### 不完整样本会被丢弃

uProf 偶尔会在 CSV 末尾多写一行不完整样本：
```
... ,0.000,...,-,...        ← IPC=0，L3 Miss % 是 "-"
```

若当成真实数据绘制，曲线会在每轮末尾垂直掉到 0、读数显示 `0.000`。
解析器对每个样本做校验，任一不满足就整行丢弃：

1. 列数必须与表头一致；
2. `L3 Miss` / `L3 Miss %` / `Ave L3 Miss Latency` 必须是合法数字（`-` 视为无效）；
3. 至少一个核心的 IPC 是合法数字；
4. 兜底：整行全 0 视为无效。

实测 177 轮中有 2 轮出现该问题，修复后从 7 个样本恢复为正确的 6 个。

## 型号兼容性（关键）

uProf 按 CPU 型号加载事件配置。本机是 **Family 0x17 / Model 0x71（Zen2, Ryzen 5 3500X）**，
而 uProf 6.0 只自带 `0x17_0x0` 和 `0x17_0x3`，型号不匹配时硬失败：

```
ERROR [CFG] 33: No .conf file found for this platform
```

`res\uprof_zen2_0x71.conf` 是 `0x17_0x3.conf` 的副本，仅把型号范围
`modellow="30" modelhigh="3f"` 扩到 `modelhigh="7f"`，让 0x71 落入匹配区间，
再用 `-i` 显式加载跳过型号表。

> 同架构（Zen2）的 core / L3 事件编码一致，因此安全。
> 但 DF（data fabric）事件在芯片间差异很大，带宽读数可能虚高——本程序不显示 DF 指标。

换 CPU 型号需按同样方法生成配置。

## 帧时间（内置 DXGI ETW）

帧时间**由程序自己采集**，不需要 OCAT、不需要 PresentMon、不需要管理员权限。

原理：订阅 `Microsoft-Windows-DXGI` ETW 提供程序
（GUID `CA11C036-0102-4A2D-A6AD-F03CFED5D3C9`）。
每帧产生一对 Present Start（事件 42）/ Stop（事件 43）；
取目标进程的 Present Start 时间戳，相邻之差即帧间隔。

- 只在**选中目标进程**时启用（混合不同进程的帧间隔没有意义）；
- 面板显示 `avg / p99 / max`，纵轴按 p99×1.3 缩放；
- 未选进程时显示 `select a target process`，采集失败时显示具体原因。

会话名用 **`PerfMonitorFrame-<本进程 PID>`**。早期用过固定名，结果是：
上一次实例被强杀后残留的会话会让新实例的 `StartTraceW` 返回
**错误 5（ERROR_ACCESS_DENIED）**——会话属于另一个安全上下文，既停不掉也开不了。
每进程独立命名后不会再碰撞。

实测（《战舰世界》，6 秒）：DXGI 事件 690 个，约 57 fps，与游戏实际帧率吻合。

> 早先版本读取 OCAT 的采集 CSV。但 OCAT 在本机无法工作：
> `GameOverlay64.dll` 静态依赖 `vulkan-1.dll`，而 System32 里该文件已被
> Windows Update 删除，`LoadLibrary` 返回错误 126，GlobalHook 建不起来，
> 永远不会产出采集文件。因此改为内置 ETW，彻底去掉这个外部依赖。

## 权限

exe 的 manifest 是 **`asInvoker`**，不弹 UAC。依据（均已实测）：

- AMD uProf 的采集驱动 `AMDProfilerLoadService` 是开机自启服务，普通权限即可读 PMU；
- DXGI ETW 会话普通权限即可开启。

若某台机器上 uProf 采集失败，可右键「以管理员身份运行」。

## 硬约束

### 路径必须纯 ASCII

**uProf 无法处理含中文的路径**——它按 OEM 代码页转码后报「文件不存在」。
程序固定使用 `%LOCALAPPDATA%\PerfMonitor`，启动时把配置复制过去再传给 uProf。

### 单实例

uProf 的 PMU 驱动同一时刻只允许一个采集客户端，第二个会让两边都失败。
程序用互斥量 `PerfMonitor.uProf.single` 防止重复启动。

> 注：不能用 `Global\` 前缀——非提权进程没有 `SeCreateGlobalPrivilege`，
> 创建会失败，互斥检查会被静默跳过。

界面显示 **NO DATA** 时会给出 uProf 的真实报错（程序把它的 stderr 收集到
`%LOCALAPPDATA%\PerfMonitor\uprof_round_<N>.log` 并解析最新一份）。

## 依赖

### 运行时

| 依赖 | 要求 |
|---|---|
| 操作系统 | Windows 10 / 11 x64 |
| CPU | AMD Zen 架构（依赖 uProf 的 PMU 事件定义） |
| AMD uProf | **必装**。提供 `AMDuProfPcm.exe` 与 PMU 内核驱动服务 `AMDProfilerLoadService`（随 uProf 安装，开机自启） |
| VC++ 运行库 | **不需要**，exe 用 `/MT` 静态链接 CRT |
| .NET / Python / Java | 不需要 |
| OCAT / PresentMon | 不需要（帧时间走内置 DXGI ETW） |
| 管理员权限 | 不需要，manifest 为 `asInvoker` |

exe 实际依赖的系统 DLL（`dumpbin /dependents` 实测）：

```
USER32.dll  GDI32.dll  ole32.dll  SHLWAPI.dll
COMCTL32.dll  ADVAPI32.dll  KERNEL32.dll
```

全部是 Windows 自带，无需任何可再发行组件。

### 编译时

| 依赖 | 要求 |
|---|---|
| Visual Studio | 含 MSVC x64 工具链（实测 VS 18 Insiders / MSVC 14.44、14.50） |
| Windows SDK | 10.0.26100（提供 `evntrace.h` / `evntcons.h`） |
| 链接库 | 全部系统库：`user32 gdi32 shell32 ole32 shlwapi comctl32 advapi32` |

无第三方库、无包管理器依赖。

## 从源码构建

需要 Visual Studio（MSVC x64）。

```bat
build.bat
```

产物：`build\PerfMonitor.exe` + `build\res\`（必须放在一起）。

> 构建路径不能含中文，MSVC 对非 ASCII 路径会出错。源码在中文目录下时，
> 先复制到如 `C:\perfmon-build` 再编译。

## 测试工具

`test\` 下两个控制台程序，可脱离 GUI 验证采集与解析：

| 程序 | 用途 |
|---|---|
| `parsetest.exe <csv>` | 用发布版同一份解析代码解析指定 CSV |
| `collecttest.exe <秒>` | 驱动完整滚动采集链路，打印每轮样本 |

无需管理员。构建：

```bat
cl /nologo /std:c++17 /EHsc /O2 /MT /DUNICODE /D_UNICODE ^
   collecttest.cpp uprof.cpp /Fe:collecttest.exe ^
   /link user32.lib shlwapi.lib
```

`collecttest` 需要在同目录有 `res\uprof_zen2_0x71.conf`。

## 已知限制

- 仅支持 AMD Zen 架构（依赖 uProf 的 PMU 事件定义）。
- 无法做进程级归属——选进程只绑定采集时间窗口。
- 数据以采集轮为粒度到达（默认 3 秒一轮），非逐毫秒刷新。
- L3 指标是 CCX 粒度，无法细分到单核。
- 帧时间需要选中目标进程，且该进程需实际产生 DXGI 呈现事件。
- 多采集客户端会互相破坏，必须单实例。
- 采集中间文件会累积在 `%LOCALAPPDATA%\PerfMonitor`（每轮约 100 KB）。

## 实测基准（本机，2026-12-13）

| 指标 | 值 |
|---|---|
| CPU | AMD Ryzen 5 3500X，6 核 6 线程，Zen2，Family 0x17 Model 0x71 |
| IPC | 0.78 – 1.11 |
| L3 Miss % | 20 – 46 % |
| Ave L3 Miss Latency | 408 – 472 cycles |
| 帧时间（DXGI ETW） | avg 18.06 / p99 20.80 / max 25.95 ms |
| 采样间隔 | 544 ms |
| uProf | 6.0.1520.0 |
| OCAT | 1.6.3（本机不可用，未使用） |
