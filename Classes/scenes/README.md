# Classes/scenes —— 场景与输入

> 负责人：**S2 表现与交互**

## 这里放什么

游戏"看得见、点得着"的那一层：

| 内容 | 例子 |
|---|---|
| 场景类 | `MenuScene`、`GameScene`、`PauseLayer`、`ResultScene` |
| 场景切换 | `SceneManager` / 直接 `Director::replaceScene` |
| 输入处理 | 键盘监听 → 转成 `Command` 交给 core |
| 节点与 core 的桥接 | 把 `core` 的实体映射成 `Sprite`，按事件刷新 |
| 相机、层级、动画 | 移动插值、切菜动画、上菜飞行动画 |

## 铁律

```
场景只做两件事：把输入变成命令，把事件变成画面。
场景不许自己算游戏规则。
```

典型错误：在 `GameScene` 里判断"这个食材能不能切"——这是 `core` 的判断，场景只负责显示"切不了"的反馈。

## 与 core 的边界

```
输入 ──► Scene 转成 Command ──► core 执行 ──► 发出 Event
                                                │
Scene 收到 Event ◄──────────────────────────────┘
       │
       └─► 更新 Sprite / 播放动画 / 刷新 HUD
```

## 不许做什么

- 不 `#include` 具体工位实现去改它的状态
- 不在场景里存游戏状态（分数、订单、计时都在 core）
- 不把 `Resources/` 的路径硬编码散落各处，统一走常量或配置

## 文件命名

`XxxScene.h` / `XxxScene.cpp`、`XxxLayer.h` / `XxxLayer.cpp`。
