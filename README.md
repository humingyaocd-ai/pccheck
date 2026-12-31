# PCCheck · 电脑基础信息核查软件

[![CI & Release](https://github.com/humingyaocd-ai/pccheck/actions/workflows/ci-and-release.yml/badge.svg)](https://github.com/humingyaocd-ai/pccheck/actions/workflows/ci-and-release.yml)
[![Latest Release](https://img.shields.io/github/v/release/humingyaocd-ai/pccheck)](https://github.com/humingyaocd-ai/pccheck/releases)
[![License: GPL-3.0](https://img.shields.io/badge/License-GPL--3.0-blue.svg)](LICENSE)
[![ThreatBook Multi-Engine](https://img.shields.io/badge/ThreatBook%20AV-0%2F28%20Clean-brightgreen)](docs/微步沙箱复测报告-v2.5.2.md)

**English Overview** · [中文说明](#中文说明)

**PCCheck** is a lightweight (~500 KB), **100% offline, read-only, zero-install, minimal-privilege (`asInvoker`)** host inventory and fast local file auditing utility written in C for **Windows Desktop (x64 / x86)**, **Windows Server Core (x64)**, and **Linux (x86_64 Static PIE + Perl)**.

- **Zero Network & Zero Intrusion**: No telemetry, no network sockets, no kernel drivers, no background services, no registry/file writes on target hosts; includes dedicated low-impact modes (`THREAD_MODE_BACKGROUND_BEGIN` + memory backoff on Windows; `nice`/`ionice` + `O_NOATIME` on Linux).
- **Office-Free Offline Reports**: Generates native DEFLATE-compressed `.xlsx` workbooks with KPI overview cards and ships a standalone offline single-file HTML diff viewer (`USB/历史对比.html`, strict CSP, zero external URLs) for field-level change comparison.
- **Reproducible Open-Source Builds**: Every release is built from public GPL-3.0 source code exclusively on GitHub-hosted runners with automated PE/ELF security hardening gates (`ASLR`, `HIGH_ENTROPY_VA`, `DEP/NX`, `NO_SEH`, `TS_AWARE`, Static PIE, Full RELRO) and `gcc -fanalyzer` zero-warning verification.
- **Code Signing & Verification**: See [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md), [SECURITY.md](SECURITY.md), and [CHANGELOG.md](CHANGELOG.md). Current releases are unsigned reproducible CI builds—always verify downloads against `SHA256SUMS.txt`.

---

<a id="中文说明"></a>
## 中文说明

**绿色免安装、离线只读、最小权限** 的跨平台主机基础信息核查与本地文件检索工具。  
支持 Windows 桌面版（x64 / x86）、Windows Server Core 命令行版（x64）、Linux（含国产 Linux / x86_64 原生加速）以及纯离线 HTML 历史报告字段级对比。

| 文档 / 入口 | 说明 |
| :--- | :--- |
| **当前版本与升级记录** | `v2.5.3`（单点版本源 [VERSION](VERSION)）· [CHANGELOG.md](CHANGELOG.md) |
| **开源协议与版权** | [GNU General Public License v3.0 (GPL-3.0)](LICENSE) · Copyright © 2026 胡明尧 |
| **代码签名政策与实施指导** | [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md) · [签名方案与实施指导文档](docs/签名方案与实施指导文档.md) |
| **安全边界与微步复测报告** | [SECURITY.md](SECURITY.md) · [微步云沙箱复测报告 (28 引擎 0/28)](docs/微步沙箱复测报告-v2.5.2.md) |
| **预报白与贡献指南** | [免费预报白与社区推广指南](docs/免费预报白与社区推广指南.md) · [CONTRIBUTING.md](CONTRIBUTING.md) |
| **Windows 本地目录一键同步** | 运行 [scripts/sync-local.cmd](scripts/sync-local.cmd) 自动同步仓库与最新 Release 至本地（默认 `F:\Project\pccheck`） |

---

## 核心设计原则

1. **只读采集，零侵入**：不修改目标主机注册表、服务、系统文件或环境变量；支持低负载/防惊扰模式（Windows 低优先级 + 仅检查可移动卷/跳过 PE 深检，Linux `nice`/`ionice` + `O_NOATIME`）。
2. **完全离线，零外联**：不包含任何网络上报、遥测、自动更新或后台驻留服务；离线 Excel（`.xlsx`）与历史差异 HTML 均无需安装 Microsoft Office。
3. **最小权限（`asInvoker`）**：不申请内核驱动、不执行底层原始磁盘扇区直读、不强制弹窗提权，严格遵守当前用户访问边界，并将读取受限路径明确计数。
4. **可复现与可核验**：全部源码公开，由 GitHub Actions 在官方托管运行器上自动编译、静态分析并执行安全门禁测试，每次发布均提供 `SHA256SUMS.txt`（支持逐字节复现验证）。

---

## 主要功能（V2.5.3）

- **基础信息并行采集**：硬件、操作系统、已安装软件（含便携/绿色软件与版本核验、数字签名摘要）、网络配置、Windows 服务、PATH、端口、Windows 功能、系统补丁、设备驱动、综合安全状态评估，按模块独立计时与失败隔离。
- **高速本地文件检索**：
  - 默认 2–3 线程 Below-Normal 低优先级并发 + 两级动态子目录工作窃取（Work-Stealing），兼顾百万文件 C 盘大目录检索速度与低 CPU/内存占用；
  - 实时分批滚动显示命中结果、已扫描数与读取受限数，支持中途取消并保留已有结果；清晰区分“部分搜索（无命中）”与真正的采集失败；
  - 支持文件/文件夹独立或联合检索、通配符与多关键词、大小与修改时间筛选、自定义排除目录；
  - 支持超长路径（`\\?\`）、突破两万条留档上限的分块存储与分页/流式导出；
  - 可选内存快照复用（带过期时间与介质变化失效保护，不建后台常驻监控）。
- **专项排查证据联动**：关键词一键关联软件、服务、进程、PATH、Windows 功能与文件命中明细，支持直接定位文件并输出专项证据报告。
- **离线历史报告对比**：独立本地单文件 `USB/历史对比.html`（严格 CSP、零外链），支持同设备核对、软件/服务/驱动/补丁/IP 与 DNS 的字段级变化识别与差异导出。
- **规范化离线 Excel 报告**：原生压缩 `.xlsx` 输出、首页汇总统计卡片、异常高亮、自动列宽、横向打印分页设置与超大结果自动分表。

---

## 代码签名与下载核验

- 本项目遵循 [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md) 管理发布签名流程。
- 在启用正式公信代码签名之前，GitHub Releases 中的 Windows 可执行文件为 **GitHub Actions 可复现构建的未签名版本**，请务必使用发布页附带的 `SHA256SUMS.txt` 核验文件完整性。
- 启用 SignPath Foundation 签名后：*Free code signing provided by SignPath.io, certificate by SignPath Foundation.*

---

## 从源码复现构建（Ubuntu 24.04 x86_64）

```bash
sudo apt-get update
sudo apt-get install -y binutils gcc gcc-multilib zlib1g-dev python3-pip nodejs
pip3 install -r requirements-dev.txt

# 1. 构建并验证 Linux 原生加速组件（Static PIE + Full RELRO）
mkdir -p USB/Windows USB/ServerCore USB/Linux/bin USB/Reports fixtures
sh scripts/native-build.sh
python3 scripts/native_test.py
python3 scripts/linux_test.py

# 2. 构建并验证 Windows x64 / x86 / Server Core x64 及全量 PE/ELF 安全门禁
PCCHECK_FIXTURES="$PWD/fixtures" sh scripts/rebuild-and-test.sh

# 3. 运行历史对比、V2.5.2 功能、压测与全量 gcc -fanalyzer 静态分析
python3 scripts/test_history_node.py fixtures
python3 scripts/test_v252_features.py
sh scripts/bench_snapshot.sh
gcc -O2 -fshort-wchar src/test/test_ranges.c -o test_ranges && ./test_ranges
sh scripts/analyze.sh
```

升级版本号时只需修改根目录 [VERSION](VERSION)（4 段格式，如 `2.5.3.0`），全部构建、测试、静态分析与 CI 流水线会自动同步。更多日常使用与现场验收说明，请参阅 [docs/使用说明.txt](docs/使用说明.txt)。

---

## 开源许可（GPL-3.0）

本项目依据 **GNU General Public License v3.0 (GPL-3.0)** 开源发布，详见 [LICENSE](LICENSE)。  
您可以自由使用、学习和修改本软件；若对外分发修改版本或基于本软件的衍生作品，必须继续以 GPL-3.0 协议开放完整源代码并保留原始版权声明。
