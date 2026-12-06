# S2 —— 表现与交互

> 负责 `Classes/scenes/` 与 `Classes/ui/`：场景、输入、渲染、UI、反馈动效、暂停/重开界面。

## 我的 AI 记录

| 日期 | 主题 | 对应代码 |
|---|---|---|
| （示例）2026-12-09 | 命令-事件桥接层 | `Classes/scenes/GameScene.cpp` |

命名：`YYYY-MM-DD-<简短英文描述>.md`，模板见 [../TEMPLATE.md](../TEMPLATE.md)。

## 提交信息约定

```
feat(scenes): <做了什么> [ai]
feat(ui): <做了什么> [ai]
```

## 我负责的范围

- 能改：`Classes/scenes/`、`Classes/ui/`
- 能读不能改：`Classes/core/`、`Classes/data/`
- 需要 core 加接口，提给 S1，不要自己改 core

## 边界提醒

场景只做两件事：**把输入变成命令**、**把事件变成画面**。规则判断一律不在这里写。
