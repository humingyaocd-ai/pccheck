# Code Signing Policy / 代码签名政策

> **Current Status / 当前状态**：  
> This repository maintains a SignPath-ready automated release pipeline and previously submitted an initial application to the **SignPath Foundation** free open-source program (deferred pending broader public community visibility and adoption; we plan to reapply as community usage grows).  
> **All Windows binaries currently published by this repository are UNSIGNED reproducible builds produced by GitHub Actions.** Please verify every download against the `SHA256SUMS.txt` published alongside each release.  
> 本仓库已就绪 SignPath 自动签名流水线，首次开源免费签名申请因仓库刚公开、暂未达到社区可见度门槛而暂缓，后续将在项目积累一定社区使用与维护记录后重新申请。在正式启用签名发布前，所有 Windows 发布版本均为 GitHub Actions 可复现构建的未签名版本，请务必使用同版本 `SHA256SUMS.txt` 校验完整性。

Once SignPath Foundation signing is enabled for releases:

> Free code signing provided by [SignPath.io](https://signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).

---

## 1. Scope of Signed Artifacts / 签名产物范围

Only official Windows PE executables built from this public repository's release workflow are eligible for signing:

- `USB/Windows/电脑基础信息核查软件-v*.exe`（Desktop x64 & x86）
- `USB/ServerCore/PCCheck-Core.exe`（Windows Server Core x64）

Exclusions / 排除项：
- **No binaries built on a developer's local machine** are ever submitted for SignPath release signing.
- **No proprietary or closed-source components** are included in signed releases.
- Linux binaries and static HTML/text files are covered by release `SHA256SUMS.txt` checksums rather than Windows Authenticode.

---

## 2. Build & Release Provenance / 构建与发布溯源

1. **Automated CI-only Builds**：Every release binary is built exclusively by `.github/workflows/ci-and-release.yml` running on **GitHub-hosted runners** (`ubuntu-24.04` / `windows-latest`) from a tagged commit (`v*`) on the protected `main` branch.
2. **Pre-Signing Security & Metadata Gate**：Before any signing request is submitted, CI automatically executes:
   - Full unit, mock-Windows, Linux, and offline HTML test suites;
   - `gcc -fanalyzer` static analysis across all C sources;
   - PE binary security inspection (`src/test/test_security.py`: standard sections, ASLR/HIGH_ENTROPY_VA/NX/NO_SEH/TS_AWARE, non-WX sections, valid PE checksum, `asInvoker` manifest, low entropy, consistent `ProductName` & `ProductVersion`).
3. **Manual Signing Approval**：Every release signing request in SignPath requires explicit manual review and approval by an assigned Approver verifying the tag, commit hash, and GitHub Actions workflow run.
4. **Post-Signing Verification**：Signed binaries are verified with `signtool verify /pa /v` on a GitHub-hosted Windows runner, and `USB/SHA256SUMS.txt` is regenerated from the final signed files before publishing the GitHub Release.

---

## 3. Team Roles & Security Controls / 团队角色与安全控制

In accordance with [SignPath Foundation Conditions for Open Source Projects](https://signpath.org/terms.html):

- **Authors & Maintainers**：Project owner (`胡明尧` / repository owner) responsible for source code maintenance and release tagging.
- **Reviewers**：Pull requests from external contributors—especially any changes affecting `src/build.py`, `scripts/`, `.signpath/`, or `.github/workflows/`—require explicit code review before merging into `main`.
- **Approvers**：Repository maintainer authorized in SignPath to manually inspect and approve or reject each release signing request.
- **Mandatory MFA**：All members with commit, review, release, or SignPath approval privileges MUST enforce multi-factor authentication (MFA / 2FA) on both GitHub and SignPath.io.
- **Branch Protection**：The `main` branch is protected against force-push and accidental deletion.

---

## 4. How Users Verify Signed Downloads / 用户验签方法

Once a release is published as signed:

1. **PowerShell**：
   ```powershell
   Get-AuthenticodeSignature .\电脑基础信息核查软件-v2.5.2-x64.exe | Format-List Status, SignerCertificate, TimeStamperCertificate
   ```
   `Status` must be `Valid`, and the signer certificate Subject must be issued to **SignPath Foundation**.
2. **Windows SDK `signtool`**：
   ```cmd
   signtool verify /pa /v 电脑基础信息核查软件-v2.5.2-x64.exe
   ```
3. **SHA-256 Checksum**（applies to both signed and unsigned releases）：
   ```powershell
   Get-FileHash .\电脑基础信息核查软件-v2.5.2-x64.exe -Algorithm SHA256
   ```
   Compare the output against `USB/SHA256SUMS.txt` from the official GitHub Release.

---

## 5. Privacy Policy & Disclaimer / 隐私声明与免责说明

- **Zero Data Collection**：This software runs **100% offline**. It never initiates network connections, never transmits telemetry, and never sends collected host inventory or search results to any external server. All generated reports remain strictly in user-chosen local directories.
- **Meaning of a Signature**：A valid SignPath Foundation signature guarantees that the executable was built unmodified by this repository's automated GitHub Actions pipeline from the corresponding public source code. The software is provided "AS IS" without warranty of any kind under the [GNU General Public License v3.0](LICENSE).
