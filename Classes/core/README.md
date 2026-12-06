# Classes/core —— 游戏逻辑内核

> 负责人：**S1 内核与架构**

## 这里放什么

游戏逻辑本身，**与渲染无关、与引擎无关**的那一半：

| 内容 | 例子 |
|---|---|
| 实体与状态机 | `Player`、`Chef`、`Ingredient`、`Dish` |
| 工位体系 | `WorkStation` 基类 + `CuttingBoard` / `Stove` / `PlateRack` / `TrashBin` |
| 命令与事件总线 | `Command`、`EventBus`、`GameEvent` |
| 时间系统 | `GameClock`（单一时钟，暂停时冻结一切计时） |
| 订单与计分 | `Order`、`OrderQueue`、`ScoreBoard` |
| 关卡加载逻辑 | `LevelLoader`（读数据、建对象，不建节点） |

## 铁律

```
core/ 里不许出现 #include "cocos2d.h"
core/ 里不许出现 cocos2d:: 任何类型
```

原因：逻辑要能脱离引擎单独编译、单独跑单元测试。守不住这条，AI 生成的逻辑代码就全是"看着对、跑起来不对"，也没法写测试拿加分。

**S2 渲染时需要的数据，由 core 通过事件/只读接口给出，不反过来让 core 依赖场景。**

## 不许做什么

- 不写 `Scene`、`Node`、`Sprite`、`Label`
- 不读文件、不读配置（那是 `Classes/data/` 的事，core 只接收数据）
- 不处理输入（输入在 `Classes/scenes/`，转成命令后交给这里）

## 文件命名

大驼峰，与类名一致：`WorkStation.h` / `WorkStation.cpp`。

## 只读，不修改

S2、S3 可以读这里的头文件来对接，**不要直接改**。需要新接口，在群里说，由 S1 改并同步。
