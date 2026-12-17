# S3 —— 数据、测试、文档与素材

> 负责 `tests/`、`docs/`、`README.md`、`Resources/`、`ai-logs/`：测试基线、文档同步、玩法数值与素材、答辩材料。

## 我的 AI 记录

| 日期 | 主题 | 对应代码 |
|---|---|---|
| 2026-12-17 | 测试竞态修复（ack 锁内 sleep / 数据竞争 / 重连时序）与重开断言 | `tests/GameTests.cpp` |
| （示例）2026-12-10 | 订单匹配与烧焦判定 | `Classes/core/GameSession.cpp` |

命名：`YYYY-MM-DD-<简短英文描述>.md`，模板见 [../TEMPLATE.md](../TEMPLATE.md)。

## 提交信息约定

```
test(core): <补了什么用例> [ai]
docs: <文档同步>
chore(build): <构建相关>
```

## 我负责的范围

- 能改：`tests/`、`docs/`、`README.md`、`Resources/`、`ai-logs/`、根目录说明文件
- 能读不能改：`Classes/core/`、`Classes/net/`、`Classes/ui/`
- 测试代码写在 `tests/`，可以测 `core/`、`net/`，但不改它们的实现

## 工作量提示

测试与文档是贯穿全程的活：每次合并后跑一遍原生测试（`README.md` 第 6 节），把断言数量同步进
`README.md` 与 `docs/项目文档.md`；AI 对话记录随代码提交同步归档，不要期末一次性补写。
