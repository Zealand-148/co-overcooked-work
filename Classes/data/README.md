# Classes/data —— 数据表、规则配置与加载

> 负责人：**S3 数据内容与质量**

## 这里放什么

"改内容不用改代码"的那一层：

| 内容 | 例子 |
|---|---|
| 数据表结构 | `RecipeTable`、`IngredientTable`、`LevelConfig` |
| 配置解析 | 读 `Resources/config/*.json` 并转成 core 能用的结构体 |
| 关卡定义 | 每关的目标分数、时长、订单池、场地布局引用 |
| 数值规则 | 加工耗时、烧焦阈值、单份售价、连击倍率 |

## 为什么单独一层

课程答辩会问"**增加一项规则或内容时需要修改哪些模块**"。
这一层就是为了让答案是："加一行配置 + 一个数据表条目，`core/` 和 `scenes/` 一行不用改。"

## 与 core 的关系

```
data/ 负责"读"和"校验"，core 负责"用"。
data/ 产出纯数据结构（struct / vector / map），不产出 cocos 节点。
```

`core/` 不读文件——它只接收 `data/` 解析好的结果。这样 core 依然能脱离引擎跑测试。

## 配置放哪

```
Classes/data/          ← 解析代码
Resources/config/      ← 实际的 json / csv 数据
```

## 不许做什么

- 不在 `data/` 里写游戏规则判断（那是 `core/`）
- 不在 `data/` 里建 `Sprite`
- 不把数据硬编码进 `core/` 的类里

## 文件命名

`XxxTable.h` / `XxxTable.cpp`、`XxxLoader.h` / `XxxLoader.cpp`。
