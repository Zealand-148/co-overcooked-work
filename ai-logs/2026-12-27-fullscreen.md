# 2026-12-27 Windows 全屏联机输入修复

用户报告 F11 全屏时打开双人联机，点输入框后切回桌面。排查发现主窗口处于最小化状态，进程仍响应，且存在可见的 Windows EDIT 子控件。Cocos2d-x 的 Win32 EditBox 在点按时会把焦点交给该窗口。

AI 辅助调整 `Classes/ui/MainScene.cpp` 和 `Classes/ui/Widgets.*`。Windows 版在原有场景中绘制输入框、光标及全选背景，保留 IPv4 校验与重连逻辑。这样可以把修复限制在加入房间的输入控件中，无需修改引擎或全局失焦策略。Android 保留旧实现。

`tests/SceneTests.cpp` 按实际视口转换坐标，验证编辑、退格、按方向键、退出编辑，并检查主窗口没有最小化或创建 EDIT。额外设置 `STOVE_TEST_FULLSCREEN=1` 时按 F11，输入 127.0.0.1，连接本机 TCP 房主，验证进入大厅、返回及还原窗口。测试结果见[场景日志](../docs/screens/scenes.txt)。本次未进行跨设备实测。
