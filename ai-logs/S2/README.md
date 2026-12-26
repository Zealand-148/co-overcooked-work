# S2 —— 表现层、交互与构建打包

> 负责 `Classes/ui/`、`Classes/AppDelegate.*`、`CMakeLists.txt`、`proj.android/`、`vs/`、`tools/`：场景、输入、渲染、UI、反馈动效、暂停/重开界面、打包。

## 我的 AI 记录

| 日期 | 主题 | 对应代码 |
|---|---|---|
| 2026-12-17 | 按 revision 增量刷新 UI + 网络状态拆分 | `Classes/ui/KitchenScene.*` |
| 2026-12-19 | Windows 厨房场景与 3D 厨师 | `Classes/ui/KitchenArt.*`、`Chef3D.*`、`proj.win32/main.cpp` |
| 2026-12-20 | 同济菜单三代并排 UI 与五关规则重做 | `Classes/ui/TongjiTheme.h`、`MainScene.*`、`KitchenScene.*`、`Classes/core/*` |
| （示例）2026-12-09 | 命令-事件桥接层 | `Classes/ui/KitchenScene.cpp` |

命名：`YYYY-MM-DD-<简短英文描述>.md`，模板见 [../TEMPLATE.md](../TEMPLATE.md)。

## 提交信息约定

```
feat(ui): <做了什么> [ai]
feat(build): <构建相关> [ai]
```

## 我负责的范围

- 能改：`Classes/ui/`、`Classes/AppDelegate.*`、`CMakeLists.txt`、`proj.android/`、`vs/`、`tools/`
- 能读不能改：`Classes/core/`、`Classes/net/`、`tests/`
- 需要 core/net 加接口，提给 S1，不要自己改 core

## 边界提醒

界面只做两件事：**把输入变成命令**、**把快照画成画面**。规则判断一律不在这里写。
`Classes/ui/` 依赖 Cocos 头文件，桌面 MSVC 不能直接编译，必须用 `tools/setup_deps.py` 准备引擎后 `gradlew assembleDebug` 验证。
