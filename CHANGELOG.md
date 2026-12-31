# 更新与升级记录 (CHANGELOG)

本项目遵循语义化版本规范，记录从 V2.5.0 基线到 V2.5.3 开源正式版的全部功能演进、真机实测优化、安全加固与发布流水线变更。

---

## [v2.5.3] - 2026-12-31（百万文件真机实测优化与无命中状态修复）

### 真机现场问题修复
- **修复文件搜索 0 命中被误标为红色“采集失败”**：在 [report.inc](src/report.inc) 与 [filefind.c](src/filefind.c) 中区分“真正无法访问目标目录（`scanned == 0`）”与“已完成海量扫描但存在权限受限目录且命中 0 条（`scanned > 0, hits == 0`）”两种语义；后者现正确显示琥珀色提醒 **`部分搜索（无命中）`**，并在工作表说明中直接给出 `部分搜索：已扫描 N 项，命中 H 条，受限 D 项` 统计，避免现场核查误判。
- **优化报告概览 KPI 卡片命名**：将首页统计卡片“工作表总数”更名为更准确的 **`数据工作表数`**（对应不含概览页的业务工作表数量）。
- **动态窗口标题版本号**：[app.c](src/app.c) 主窗口标题由 [VERSION](VERSION) 单点版本源自动派生（`电脑基础信息核查软件 V2.5.3`），彻底消除测试与构建脚本中的硬编码版本号。

### 百万文件搜索提速（严格保持零高占、低扰动约束）
- **默认开启低优先级有限并发（2–3 线程）**：[security.c](src/security.c) 默认关闭旧版单线程节流（`slow_search = 0`），自动在多核且内存占用 `< 70%` 时启用 2 线程（2–3 核）或 3 线程（≥4 核），全部工作线程运行于 Below-Normal（`-1`）低优先级；如需极端保守模式，仍可在「更多」菜单或低扰动模式一键切换单线程。
- **两级动态子目录工作窃取（Work-Stealing）**：针对实机 C 盘单盘占全机 80%+ 文件（如 113 万/132 万）导致跨盘并发退化为单核的问题，[filefind.c](src/filefind.c) 实现了有界两级子目录任务队列（`MAX_SUBTASKS = 512`，锁保护安全入队/出队与 `pendingSplits` 协作，超限无缝回退深度遍历且严格处理取消态），可将 `C:\Windows\WinSxS`、`C:\Windows\System32`、`C:\Users` 等巨型目录均衡分配给 2–3 个低优先级线程并发扫描，在不提升 CPU/内存峰值的前提下显著缩短耗时。
- **优化节流睡眠粒度**：放宽单线程节流模式（`slow_search = 1`）与 HDD 机械盘自动退避的 `Sleep` 频率，大幅减少百万级枚举中的无谓空等耗时，同时保持 `low_impact` 无惊扰模式（`THREAD_MODE_BACKGROUND_BEGIN` + 75% 内存退避）行为完全不变。

---

## [v2.5.2.2] - 2026-12-30（微步云沙箱复测汇总与发布附件命名规范化）

### 沙箱复测验证结论
- 完成微步云沙箱 S（`Win10 1903 64bit`）三端无签名版本实测，详见 [docs/微步沙箱复测报告-v2.5.2.md](docs/微步沙箱复测报告-v2.5.2.md)：
  - **28 家多引擎全部 `0 / 28` 零检出**（x64 桌面版、x86 桌面版、Server Core 命令行版全绿）；
  - 静态 PE 异常 100% 清零（标准 7 节 PE、熵值 `4.819–5.076`、正常时间戳 `2026-12-30`、完整版本信息）；
  - **x64 桌面版与 Core 版均已摘除“恶意”判定（未知）**，3 版自身进程均为 0 外联、0 释放文件、0 子进程；
  - 原始 JSON 按 PID 归因确认：x86 版 IoA `DarkHotel` 误判由沙箱环境内 80 个系统/预装背景进程（29 条外部告警 + 47 个背景释放文件）叠加未签名只读采集引起，已附标准误报申诉文案。

### 流水线与文档更新
- 规范 GitHub Release 独立可执行附件为纯 ASCII 文件名（`PCCheck-v2.5.2-x64-unsigned.exe`、`PCCheck-v2.5.2-x86-unsigned.exe`、`PCCheck-Core-v2.5.2-x64-unsigned.exe`，启用签名后为 `-signed.exe`），避免 GitHub 自动剥离中文导致附件名截断（USB 便携压缩包内仍保留完整中文文件名）。

---

## [v2.5.2] - 2026-12-30（GPL-3.0 开源与 SignPath CI 就绪版）

### 新增功能（覆盖 V2.5.2 全部 23 项代码开发目标）
- **文件检索全面升级**：
  - 支持搜索过程中实时分批滚动刷新命中结果，实时展示已扫描数、命中数与读取受限数，取消搜索后保留已命中记录；
  - 新增文件夹名称独立搜索（仅文件 / 仅文件夹 / 文件与文件夹联合检索）；
  - 支持自定义排除目录与超长路径（`\\?\`）遍历，消除 260 字符路径截断漏检；
  - 突破 20,000 条留档上限，采用分块存储、分页查看与流式导出，并明确记录未能保存数量；
  - 新增索引有效时间提示、指定目录手动刷新、可移动介质变更失效处理与定位前实时存在性校验；
  - 支持 Linux 文件搜索索引复用、文件夹标识（`<文件夹>`）与自定义排除目录。
- **采集调度与无惊扰模式**：
  - 基础信息多模块有限并行采集，支持单模块独立计时、失败隔离与单独中止；
  - 新增 Windows 无惊扰低负载模式（`low_impact` / `removable_only` / `no_pe_inspect`，线程背景优先级 `THREAD_MODE_BACKGROUND_BEGIN` + 75% 物理内存退避）；
  - 新增 Linux 无惊扰运行支持（`nice`/`ionice`、`O_NOATIME` 保留文件访问时间、`PCCHECK_LOW_IMPACT=1`）。
- **检索性能零峰值提速**：
  - 动态调用 `FindFirstFileExW`（`FindExInfoBasic + FIND_FIRST_EX_LARGE_FETCH`），合并父目录属性判断并消除热路径冗余 `GetFileAttributesW` / `GetEnvironmentVariableW` 调用，在不拉高 CPU 与内存占用的前提下显著提速。
- **软件识别、专项排查与安全评估**：
  - 增强便携版/绿色软件按需核验、版本与安装依据核对、PE 文件数字签名摘要直接展示；
  - 打通专项排查与文件快照命中明细的直接联动、文件定位与专项报告并入；
  - 增加离线补丁基线对照（`baseline.txt`）、主机安全状态综合评估与可选本地诊断日志。
- **历史报告对比、Excel 规范化与界面体验**：
  - 独立离线 `USB/历史对比.html` 升级为字段级差异对比（软件版本升降级、服务启动状态、驱动版本、IP/DNS、补丁变化、同设备身份核对、自动忽略非关键时间戳与差异 Excel 导出）；
  - 原生离线 `.xlsx` 新增 DEFLATE 压缩、首页统计卡片、异常高亮、自动列宽、横向打印设置、重复表头、页码页脚与超大结果分表；
  - 统一列表表头排序、通用右键菜单、`Ctrl+F`/`Ctrl+A`/`Ctrl+C`/`F5`/`Esc` 快捷键与虚拟列表展示。

### 安全性与沙箱误报根因整改
- **微步云沙箱静态 PE 异常全面修复（对比 v2.5.0 报告）**：
  - 通过定制 PE 链接脚本将 ELF 泄漏的 13 个异常节区合并为标准 7 节（`.text/.data/.rdata/.bss/.idata/.rsrc/.reloc`）；
  - 将清零的 `1970-01-01` 编译时间戳修复为确定性非零发布时间戳（`SOURCE_DATE_EPOCH`，默认 `1798588800`）；
  - 将内嵌图标由高熵 PNG 改为标准未压缩 32-bit BGRA Windows DIB，全文件熵值由 `6.71` 降至 `4.82–5.08`；
  - 统一资源语言为 `0x0804`，清单 [app.manifest](src/app.manifest) 同步 `version="2.5.2.0"` 与 Win7–Win11 兼容 GUID，补齐 `CompanyName` / `InternalName` 版本资源。
- **国际安全标准加固（BinSkim / OpenSSF / SEI CERT C / OWASP ASVS）**：
  - Windows PE 全量启用 `ASLR`、`HIGH_ENTROPY_VA`（x64）、`DEP/NX`、`NO_SEH`、`TS_AWARE`、`-fstack-protector-strong`、`-ftrivial-auto-var-init=zero` 与合法 PE Checksum；
  - Linux `pc-native-x64` 重构为 `static-pie`（`ET_DYN`）+ Full RELRO（`BIND_NOW`）+ 不可执行栈 + `-fstack-clash-protection` + `_FORTIFY_SOURCE=3`；
  - 清除 `src/native.c` 中 `strcpy`/`atoi`/`localtime` 等 CERT C 风险函数；
  - 强化对抗性安全测试（PE/PKCS#7 越界解析、ZIP 炸弹/中央目录不一致、BiDi RLO 消毒、诊断日志 CRLF 注入、`O_NOFOLLOW` 符号链接防护）；全量 16 个 C 源文件 `gcc -fanalyzer` 零警告。

### 开源治理与 GitHub 云端流水线
- 以 **GNU General Public License v3.0 (GPL-3.0)** 开源托管至 https://github.com/humingyaocd-ai/pccheck ；
- 新增 [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md)、[SECURITY.md](SECURITY.md)、[docs/签名方案与实施指导文档.md](docs/签名方案与实施指导文档.md) 与 [default.xml](.signpath/artifact-configurations/default.xml)；
- 配置 GitHub Actions（[.github/workflows/ci-and-release.yml](.github/workflows/ci-and-release.yml)）实现全自动编译、PE/ELF 安全门禁、静态分析、Release 发布（同时输出 USB 压缩包与 3 个独立 Windows EXE）及 SignPath Foundation 一键接入；
- 升级 [scripts/enterprise-sign.ps1](scripts/enterprise-sign.ps1) 支持 RFC 3161 时间戳参数，新增 [scripts/sync-local.cmd](scripts/sync-local.cmd) 用于 Windows 本地目录（如 `F:\Project\pccheck`）与 GitHub 仓库及最新 Release 一键同步。

---

## [v2.5.2-RC1] - 2026-12-29
- 初始源码基线导入：具备基础系统信息采集、初步文件搜索（20,000 条留档与 260 字符路径上限）、整行历史对比与离线 Excel 导出。

## [v2.5.0] - 早期发布基线
- 早期验证版本，微步云沙箱静态检测检出未签名、13 节异常 PE 节表、零时间戳及 `6.71` 高熵资源，已在 V2.5.2 全部根因整改。
