# S3 —— 数据内容与质量

> 负责 `Classes/data/`、`Resources/config/`：数据表、菜品规则、订单系统、关卡设计、测试、构建打包。

## 我的 AI 记录

| 日期 | 主题 | 对应代码 |
|---|---|---|
| （示例）2026-12-10 | 订单匹配与烧焦判定 | `Classes/core/Order.cpp` |

命名：`YYYY-MM-DD-<简短英文描述>.md`，模板见 [../TEMPLATE.md](../TEMPLATE.md)。

## 提交信息约定

```
feat(data): <做了什么> [ai]
test(core): <补了什么用例> [ai]
chore(build): <构建相关>
```

## 我负责的范围

- 能改：`Classes/data/`、`Resources/config/`
- 能读不能改：`Classes/core/`、`Classes/scenes/`、`Classes/ui/`
- 测试代码写在 `tests/`，可以测 `core/`，但不改 `core/` 的实现

## 工作量提示

你这边偏重（22.5 人·天）。第一周内定下来：**单元测试挪给 S1** 还是 **订单系统挪给 S2**，二选一，写进 `docs/00`。
