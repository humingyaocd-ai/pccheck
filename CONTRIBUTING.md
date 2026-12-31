# Contributing to PCCheck / 参与贡献指南

Thank you for your interest in contributing to **PCCheck**!  
感谢您关注并参与 **电脑基础信息核查软件（PCCheck）** 的开源共建！

---

## Core Boundaries / 不可违背的设计红线

All contributions MUST preserve PCCheck's core safety and auditability guarantees:

1. **100% Offline & Read-Only / 纯离线只读**：No network requests, no telemetry, no automatic updates, no kernel drivers, no raw physical disk sector reads, and no modification of target host system settings.
2. **Minimal Privilege / 最小权限**：Keep `asInvoker` in `src/app.manifest`; never force UAC elevation prompts.
3. **Zero Obfuscation / 严禁加壳混淆**：No packers (e.g., UPX), no runtime code encryption, no anti-VM/anti-sandbox evasion logic.
4. **Pure GPL-3.0 / 纯开源合规**：Do not introduce closed-source binaries or license-incompatible third-party code.

---

## Pull Request & Security Gate / PR 与安全门禁要求

Before opening a Pull Request:

1. Fork the repository and create a topic branch from `main`.
2. Ensure all local checks pass cleanly on Ubuntu 24.04 x86_64:
   - `sh scripts/native-build.sh && python3 scripts/native_test.py && python3 scripts/linux_test.py`
   - `PCCHECK_FIXTURES="$PWD/fixtures" sh scripts/rebuild-and-test.sh` (includes `src/test/test_security.py`)
   - `python3 scripts/test_history_node.py fixtures && python3 scripts/test_v252_features.py`
   - `sh scripts/analyze.sh` (`gcc -fanalyzer` must exit with 0 warnings)
3. **Version bumps**：Only edit the root [VERSION](VERSION) file (4-part format such as `2.5.3.0`) and update [CHANGELOG.md](CHANGELOG.md).
4. **Build & CI review**：Any PR touching `src/build.py`, `scripts/`, `.signpath/`, or `.github/workflows/` receives stricter maintainer review to protect release provenance (see [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md)).

## Field Testing Feedback / 真机验收反馈

Real-machine testing on Windows 10/11 (x64/x86), Windows Server / Server Core, and domestic Linux distributions (UOS, Kylin, EulerOS, etc.) is especially welcome! Please use the **Field QA / Real-Machine Report** issue template when sharing results.
