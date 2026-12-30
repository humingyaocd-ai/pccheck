# GitHub 开源发布与 SignPath Foundation 免费签名申请操作清单

本清单按先后顺序整理了将本项目开源到 GitHub 并申请 **SignPath Foundation（0 元公信代码签名）** 的全部步骤。  
仓库中已经预先配置好：`LICENSE`（GPL-3.0）、`README.md`、`CODE_SIGNING_POLICY.md`、`SECURITY.md`、`.gitignore`、`.signpath/artifact-configurations/default.xml` 和 `.github/workflows/ci-and-release.yml`。

---

## 第一步：准备 GitHub 账号与公开仓库（必须开启 2FA）

1. 登录 GitHub，进入 **Settings → Password and authentication**，确认已开启 **两步验证（2FA / MFA）**（SignPath 强制要求）。
2. 新建一个 **Public（公开）** 仓库，例如 `pccheck`（或 `PCCheck`），**不要**勾选初始化 README / License（项目目录里已经准备好）。
3. 在本地源码目录初始化 Git 并推送到 `main` 分支：
   ```bash
   cd PCCheck-2.5.2
   git init -b main
   git add .
   git commit -m "Release v2.5.2 under GPL-3.0 with SignPath CI workflow"
   git remote add origin https://github.com/<你的用户名>/<仓库名>.git
   git push -u origin main
   ```
4. 在 GitHub 仓库进入 **Settings → Branches / Rules → Rulesets**，给 `main` 分支开启保护规则：
   - 禁止强制推送（Block force pushes）；
   - 禁止删除分支（Restrict deletions）。
5. 进入仓库 **Actions** 页面，确认刚才推送触发的 `CI & Release (SignPath Ready)` 工作流全部绿色通过。

---

## 第二步：先发布一个正式的 `v2.5.2` 版本（SignPath 审核硬前提）

SignPath Foundation 要求申请项目**已经发布过可供下载的正式版本**，且页面上清楚描述了软件功能与签名状态：

```bash
git tag v2.5.2
git push origin v2.5.2
```

推送标签后，GitHub Actions 会自动编译、跑完所有安全测试与静态分析，并自动生成一个 GitHub Release（附带 `PCCheck-v2.5.2-USB-unsigned.zip` 和 `SHA256SUMS.txt`）。

---

## 第三步：提交 SignPath Foundation 免费开源签名申请

1. 打开 SignPath Foundation 申请页：https://signpath.org/
2. 填写申请表单，关键信息参考如下：
   - **Repository URL**：`https://github.com/<你的用户名>/<仓库名>`
   - **License**：`GPL-3.0`（纯 OSI 开源协议，无商业双许可，无闭源组件）
   - **Code Signing Policy URL**：`https://github.com/<你的用户名>/<仓库名>/blob/main/CODE_SIGNING_POLICY.md`
   - **Release / Download URL**：`https://github.com/<你的用户名>/<仓库名>/releases`
   - **Build System**：GitHub Actions（GitHub-hosted runners: `ubuntu-24.04` / `windows-latest`）
   - **Signed Artifacts**：仅签名本仓库自行编译的 3 个 Windows PE 可执行文件（`电脑基础信息核查软件-v*-x64.exe`、`电脑基础信息核查软件-v*-x86.exe`、`PCCheck-Core.exe`）
3. 等待 SignPath 团队人工审核（通常数天到两周，审核邮件会发送到你填写的邮箱）。

---

## 第四步：审核通过后接入自动签名（无需改代码）

收到 SignPath 审核通过通知并完成 SignPath 账号 2FA 配置后：

1. **在 GitHub 安装 SignPath GitHub App**：按 SignPath 控制台提示安装官方 GitHub App，并授权给你的 `pccheck` 仓库（Action v3 必需）。
2. **在 SignPath 控制台完成项目配置**：
   - 记录 **Organization ID**（右上角组织名处查看）；
   - 创建/打开项目，设置 **Project Slug**（默认 `pccheck`），关联 Trusted Build System `GitHub.com` 与你的仓库 URL；
   - 创建 Artifact Configuration（Slug 填 `default`），直接粘贴本仓库 `.signpath/artifact-configurations/default.xml` 的内容；
   - 创建 Signing Policy（Slug 填 `release-signing`），绑定 SignPath Foundation 签发的正式证书，开启 **Origin verification** 与 **Manual approval（人工审批）**；
   - 创建一个仅具 `Submitter` 权限的 CI 用户并生成 API Token。
3. **在 GitHub 仓库 Settings → Secrets and variables → Actions 中配置**：
   - **Secret（密钥）**：
     - `SIGNPATH_API_TOKEN` = 上一步生成的 CI 用户 API Token
   - **Variables（变量）**：
     - `SIGNPATH_ORGANIZATION_ID` = 你的 SignPath Organization ID
     - `SIGNPATH_PROJECT_SLUG` = `pccheck`（与 SignPath 中一致）
     - `SIGNPATH_SIGNING_POLICY_SLUG` = `release-signing`
     - `SIGNPATH_ARTIFACT_CONFIGURATION_SLUG` = `default`
     - `SIGNPATH_ENABLED` = `true`
4. **更新政策状态并打新标签发布首个签名版**（例如 `v2.5.3` 或 `v2.5.2-signed`）：
   - 将 `README.md` 和 `CODE_SIGNING_POLICY.md` 顶部的“当前状态”更新为已启用 SignPath Foundation 签名；
   - 推送新标签（如 `git tag v2.5.3 && git push origin v2.5.3`）；
   - 工作流执行到 `signpath-sign` 时会自动暂停等待审批，你在 SignPath 控制台核对 commit 哈希后点击 **Approve**；
   - 随后工作流会自动下载已签名的 3 个 EXE、在 Windows Runner 上执行 `Get-AuthenticodeSignature` 验签、刷新 `SHA256SUMS.txt` 并发布最终带签名的 GitHub Release。

---

## 第五步：拿签名版做最终预报白（拉满通过率）

拿到首个带 **SignPath Foundation** 签名的正式版后，建议把签好名的 3 个 EXE 提交一次：
- Microsoft Security Intelligence（选 Software developer）：https://www.microsoft.com/en-us/wdsi/filesubmission
- 微步云沙箱复检：https://s.threatbook.com/
- 火绒安全论坛误报区：https://bbs.huorong.cn/
