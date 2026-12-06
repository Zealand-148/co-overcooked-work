# Classes/ui —— HUD 与菜单控件

> 负责人：**S2 表现与交互**

## 这里放什么

可复用的界面控件与浮层，**不承载游戏逻辑**：

| 内容 | 例子 |
|---|---|
| HUD | 分数条、倒计时、目标进度 |
| 订单面板 | `OrderPanel`、`OrderCard`（显示订单内容与剩余时间） |
| 暂停 / 结算界面 | `PauseMenu`、`ResultPanel` |
| 通用控件 | 按钮封装、提示气泡、飘字、进度环 |

## 为什么和 scenes 分开

`scenes/` 是"一局游戏的容器"，`ui/` 是"可以搬来搬去的零件"。
订单面板在 `GameScene` 用，结算界面也想复用同一套飘字——分开才好复用，答辩时也好讲职责划分。

## 铁律

```
ui/ 不直接读 core 的内部状态，只吃传入的数据。
```

正确：`OrderPanel::refresh(const std::vector<OrderView>& orders)`，`OrderView` 是 core 给出的只读快照。
错误：`OrderPanel` 里持有一个 `OrderQueue*` 然后自己遍历判断。

## 不许做什么

- 不修改任何游戏状态（分数、订单、计时）
- 不在控件里写业务规则（"超时扣多少分"是 core 的事）
- 不做场景切换（那是 `scenes/` 的事，通过回调或事件通知）

## 文件命名

`XxxPanel.h` / `XxxPanel.cpp`、`XxxWidget.h` / `XxxWidget.cpp`。
