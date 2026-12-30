# Security Policy / 安全政策

## 设计与安全边界

电脑基础信息核查软件（PCCheck）严格遵守以下只读、离线、最小权限安全边界：

1. **离线只读**：不发起任何网络请求，不修改注册表、系统服务、启动项或目标文件；支持无惊扰/低负载运行模式。
2. **最小权限**：清单声明 `asInvoker`，不诱导提权、不加载内核驱动、不执行底层物理扇区直读。
3. **编译与二进制加固**：
   - Windows PE：`ASLR`、`HIGH_ENTROPY_VA`（x64）、`DEP/NX`、`NO_SEH`、`TS_AWARE`、栈保护（`-fstack-protector-strong`）、自动变量清零（`-ftrivial-auto-var-init=zero`）、标准 7 节 PE 布局、无 `W+X` 节、无加壳/混淆、完整 PE 校验和；
   - Linux ELF：Static PIE（`ET_DYN`）、Full RELRO（`BIND_NOW`）、不可执行栈、`stack-clash-protection`、`_FORTIFY_SOURCE=3`、`O_NOFOLLOW` 防符号链接穿越；
   - 离线 HTML 历史对比：严格 Content-Security-Policy（CSP）、零外链资源、纯 DOM 文本转义防 XSS；
   - 自动化安全门禁：每次构建均运行 `src/test/test_security.py` 与 `gcc -fanalyzer`。

## 安全漏洞反馈

如果您发现本软件存在安全漏洞、权限越界、解析崩溃或潜在误报根因，请通过以下方式负责任地披露：

- 优先通过本 GitHub 仓库的 **Security → Advisories → Report a vulnerability**（Private Vulnerability Reporting）私密提交；
- 或在不含敏感主机数据的前提下提交 GitHub Issue，附上受影响版本号、复现步骤与预期行为。

## 杀软误报说明

若安全软件或云沙箱对未签名/新发布版本产生启发式误报：
1. 请先核对文件 `SHA256SUMS.txt`（及正式启用后的 SignPath Foundation 数字签名），确认文件未被篡改；
2. 严禁盲目关闭终端安全软件或将整个未知目录加入排除项；
3. 欢迎将安全软件名称、引擎版本及检测报告提交到仓库 Issue，以便我们持续排查并向对应安全厂商提交官方复核。
