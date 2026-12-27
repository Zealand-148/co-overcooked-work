# 2026-12-27 局域网联机修复与 Android v1.2.1 打包

## 目标

- 同步 GitHub 最新版本（`a91612b`，今日菜单 / 按需厨房 / 协议 v5）。
- 修复“同一局域网无法加入房间”的问题。
- 生成可直接安装的 Android 安装包。

## 完成内容

- 用 GitHub API 拉取 `a91612b` 的文本 diff 并应用到本机；二进制截图改用 API blob 补齐，保持与远端文档一致。
- 房主大厅新增“放行防火墙”按钮：`ShellExecuteExW` 以管理员权限调用系统 `netsh`，添加入站 TCP 47077 规则（`profile=any`）。
- 交付包附带 `允许局域网联机.bat`，支持右键管理员运行。
- Windows 房主 IPv4 过滤 `169.254.*`、回环、Hyper-V/WSL/VMware/VirtualBox/TAP/Tunnel/VPN 等虚拟网卡，并按网关、网卡类型、私有地址打分。
- Android 房主 IPv4 过滤 `169.254.*`，优先 `wlan`/`ap`/`swlan`。
- 联机失败提示补充“同一 Wi-Fi、放行 TCP 47077、两台设备同一版本”。
- 新增 `SceneTests` 的房主大厅防火墙入口检查，以及本机真实 Wi-Fi IPv4TCP 加入自测。
- 安装 JDK 17、Android SDK 33、build-tools 30.0.3/33.0.2、NDK 23.1.7779620、CMake 3.22.1，构建 arm64 release APK。
- 生成 Windows v1.2.1 ZIP、Android APK、SHA-256 与安装说明。

## 验证

- 规则与联机：15 组 947 项断言通过。
- Windows 场景：17 项检查通过（含防火墙入口、F11 输入、TCP 加入、双人同步、暂停、重开）。
- 本机局域网自测：房主监听 `0.0.0.0:47077`，客户端经 Wi-Fi IPv4 成功加入。
- APK：`aapt2` 检查包名/版本/SDK，`apksigner` 验证 v1/v2 签名，确认 `arm64-v8a` 原生库、Resources 与 22 个音频文件。

## 边界

- 未在两台实体手机上做 Wi-Fi 真机联机验收；本机没有连接 Android 真机/模拟器。
- APK 使用本机调试证书签名，正式发布需改用独立密钥。
