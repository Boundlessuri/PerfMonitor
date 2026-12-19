# PerfMonitor — 待办 / 未完成清单（本地备份，方便下轮继续）

> 更新时间：2026-12-19（最近提交 c7fa02c 之后的一轮）

## 已完成的大项（简要）
- uProf 配置：范围匹配（family/modellow/modelhigh）、同家族回退放宽、用户覆盖 `uprof_conf.txt`（现在也会放宽 model 区间，修复 Model out of range）、处理器页配置选择（同家族 ≤6 行）
- CSV 解析：`Ave L3 Miss Latency (ns)` 别名、可选 L3 列、nan/inf 拒绝、IPC 跳过无效格
- 指标：IPC、L3 缺失率、分核心占用、帧时间、有效频率、功耗、温度（含每 CCD）、VID、内存带宽、分支预测失误
- 温度/电压：SMN 0x59800（−49 修正）、SVI2 0x5A010（Zen4/5 已门禁为不可用）、每 CCD 偏移表
- 报告：KPI + 3×3 卡、指标详情（大图/悬停十字线/最大值）、分核占用子目录（>20 核 8 列）、单核详情、结论与建议（72°C/1.36V 规则、AMD 规格最高加速 + PBO +0.2 GHz）
- 帧时间统计 v2：fps_avg / fps_1low / fps_01low / frame_p50 / frame_p999 / stutter_n / stutter_thr，详情页按 Open Design 显示 + 阈值虚线 + 悬停卡顿标记
- 报告列表：滚动（滚轮 + 可见 6px 滚动条）、搜索框、收藏星标（favorites.txt）、全部/收藏筛选、导出 CSV、删除（带确认）、对比（A vs B 表格）、批量删除
- 监控页：默认 6 张卡（可选）、选择面板、下拉立即生效、uProf 轮长 2s、阶段配置缓存、重绘门控（timer2 仅监控页）、常驻 backbuffer、VecStats 缓存、FeedFrames 120s 裁剪、g_detSer 清理
- 安装器：内嵌 inpoutx64 驱动 + DLL、UAC 提权安装、DriverCreated 记录只删自己创建的驱动服务；不再嵌入 AMD 的 uProf 配置
- 开源：MIT LICENSE、README、THIRD_PARTY_NOTICES.md、.github/workflows/build.yml、build.bat 使用 vswhere、src/amd_models.h（587 型号规格）
- 清理：删除 alias_diag.txt / diag.txt 调试写入

## 尚未做（优先级从高到低）
1. 对比视图：仅做 KPI 表格（A/B/Δ），未做双曲线叠图、未做「对比」高亮态与对比选择步骤提示
2. 批量删除：已做勾选 + 确认删除，但没有复选框图形（仅底色高亮），也没有「全选/全不选」
3. 内置示例报告 / 恢复内置示例报告：本项目没有内置示例报告（全部是本地真实报告文件），无对应功能
4. 日期分组吸顶、搜索筛选快捷键、键盘焦点环（Open Design 定稿提及，未做）
5. 监控页 / 处理器页卡片内边距字号逐像素对齐 Open Design 定稿；配色对比度（12px 彩字 <4.5:1）；DPI 缩放（只有 dpiAware）；最小窗口尺寸
6. 定时器 3 与 RefreshPoll 的无条件失效未改（重绘门控只做了 timer 2）
7. uProf 失败时仪表盘不全灭（SysTick 依赖 g_st.running）—用户明确说不做
8. 安装器/系统：PDH 功耗实例名写死 RAPL_Package0_PKG、Thermal Zone 开尔文过滤 bug、每 CCD 温度表比 k10temp 窄、每 CCD 只显示前 2 个且不进报告
9. 更多 uProf 指标（L2 Miss pti、L1 DC Miss、DTLB、Mixed SSE/AVX Stalls、GFLOPs…）、GPU 占用/显存 PDH、每通道内存带宽、每核心 IPC/频率、SMBIOS 内存信息
10. 产品功能：报告重命名、全局热键、托盘图标、开机自启 Run 键、阈值告警、深色主题、i18n
11. 开源杂项：LICENSE holder 名、SPDX 头、.gitattributes/.editorconfig、CONTRIBUTING/ISSUE 模板/SECURITY/CHANGELOG/docs、截图、packagePerfMonitor-v1.0.zip 仍是旧包（未重建，需 cleanup）、package/PerfMonitor 暂存目录里有 diag.txt/log.txt/smntest.exe/work/
12. test/collecttest.cpp 编译不过（Start 签名已变）
13. uProf 每 400ms 轮询改事件驱动；CSV 解析缓存列布局；DrawCoreCard 每帧全量画线未降采样
