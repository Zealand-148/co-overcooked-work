# Git 协作规范（三人版）

> 适用仓库：`co-overcooked-work`（StoveSquad 灶台小队）。规则越少越好，但下面几条是底线。

## 一、一次性配置（每人 clone 后第一件事）

```bash
git config user.name  "你的名字"
git config user.email "你的 GitHub 账号邮箱"
git config --global core.autocrlf false
```

必须用**本人 GitHub 账号绑定的邮箱**，否则提交记录挂不到你头上，课程核查个人贡献时算不到。

## 二、分支模型

| 分支 | 用途 | 谁可以推 |
|---|---|---|
| `main` | 始终可编译、测试通过的交付分支 | 只经 PR 合并 |
| `feat/s1-<主题>` | S1 规则内核 / 联机权威 | S1 |
| `feat/s2-<主题>` | S2 表现层 / 构建打包 | S2 |
| `feat/s3-<主题>` | S3 数据 / 测试 / 文档 | S3 |

开新分支：`git switch main && git pull --rebase && git switch -c feat/s2-ui-node-reuse`

## 三、每天的标准动作

```bash
# 开工前：先同步别人的更新，再写自己的东西
git switch main && git pull --rebase
git switch feat/s2-ui-node-reuse && git rebase main

# 写完后：提交自己的改动
git add <只 add 自己改的文件>
git commit -m "feat(ui): 订单卡常驻节点按需更新 [ai]"

# 推自己的分支，开 PR 请另一人 review 后合并
git push -u origin feat/s2-ui-node-reuse
```

**要点**：不需要「每写一行前都先拉」。正确顺序是**开工前同步一次、提交前再同步一次、推送后由 PR 合入**。只有当你改的文件别人也可能改（见第五节共享文件）时，才需要在动手前先看最新版本。

## 四、提交信息

- 前缀：`feat / fix / test / docs / refactor / chore`，可带范围 `feat(net):`、`test(core):`。
- AI 辅助的提交末尾加 `[ai]`，并与 `ai-logs/` 里的记录对应。
- 一个提交只做一件事；不要一次提交整个文件夹的无关改动。

## 五、文件所有权（避免冲突的根本）

| 目录 / 文件 | 主要修改人 | 其他人 |
|---|---|---|
| `Classes/core/` | S1 | 只读 |
| `Classes/net/Protocol.*`、`RoomController.*`、`LanTransport.*` | S1（S3 可加测试） | 只读 |
| `Classes/ui/`、`Classes/AppDelegate.*` | S2 | 只读 |
| `CMakeLists.txt`、`proj.android/`、`vs/`、`tools/` | S2 | 只读 |
| `tests/`、`docs/`、`README.md`、`Resources/`、`ai-logs/` | S3 | 只读，可提 PR |

共享头文件（`Classes/core/GameTypes.h`、`Classes/net/Protocol.h`、`Classes/net/RoomController.h`）改动前在群里说一声，定完当周冻结；需要别人配合时先发 PR 说明再改。

## 六、哪些文件可以传、哪些不传

**传**：源码 `Classes/`、`tests/`、`docs/`、`README.md`、`CMakeLists.txt`、`proj.android/`、`tools/`、`third_party/json.hpp`（单个头文件，已入库）、`.gitattributes`、`.gitignore`、`ai-logs/`、根目录 PDF 说明、`团队分工/`。
**不传**：`build/`、`.vs/`、`_build_check/`、`_incoming/`、`*.apk`（`dist/` 的 APK 改放 Release，见下）、`third_party/cocos2d-x/`（引擎源码和预编译库，用 `tools/setup_deps.py` 重新拉取）、`*.user`、`.DS_Store`、`Thumbs.db`。

已检查 `.gitignore` 覆盖以上条目；如发现误传大文件，用 `git rm --cached <文件>` 从索引移除并补进 `.gitignore`（保留本地文件）。

## 七、合并前检查

- [ ] `git status` 干净，没有把 `build/`、`.vs/`、APK 加进去
- [ ] 原生测试通过（`README.md` 第 6 节），断言数变化已同步到文档
- [ ] 改了共享头文件/协议：已在 `docs/项目文档.md` 第 5 节登记
- [ ] 至少 1 人 review；合并用 squash 或 rebase，保持 `main` 线性

## 八、出问题时

- 冲突：先 `git pull --rebase`，逐个解决冲突文件后 `git add` + `git rebase --continue`；拿不准就 `git rebase --abort` 回退再在群里问。
- 推送被拒：说明远端有新提交，先 `git pull --rebase origin <分支>` 再推。
- 不确定要不要回滚：`git revert <提交>` 而不是 `reset --hard`。
