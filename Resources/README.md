# Resources —— 游戏资源

## 这里放什么

运行时需要加载的一切非代码文件：

```
Resources/
├── config/       配置表（json / csv）：菜品、关卡、数值
├── images/       图片：角色、食材、工位、UI
├── fonts/        字体
├── audio/
│   ├── bgm/      背景音乐
│   └── sfx/      音效
└── maps/         关卡地图（tmx / json）
```

## 体积红线

| 情况 | 做法 |
|---|---|
| 单文件 < 10 MB，总量 < 50 MB | 直接提交 |
| 单文件 10–100 MB | 用 **Git LFS**（见下） |
| 单文件 > 100 MB | **GitHub 会直接拒绝 push**，必须压缩或拆分 |

提交前先看一眼体积：

```bash
git status --short
du -sh Resources/
```

## Git LFS（超过 50 MB 时启用）

```bash
git lfs install
git lfs track "Resources/audio/**"
git add .gitattributes
git commit -m "chore: 音频启用 Git LFS"
```

## 命名规范

全小写 + 下划线，能一眼看出是什么：

```
✅  ingredient_tomato.png
✅  sfx_cut_01.wav
✅  bgm_kitchen_loop.mp3
❌  新建图片(1).png
❌  a.png
❌  最终版最终版真的最终版.png
```

## 不许做什么

- 不提交 PSD / Aseprite 源文件（放网盘，仓库只放导出的 png）
- 不提交 `bin/`、`obj/` 里复制出来的资源副本
- 不提交来源不明的素材——课程要求注明第三方素材的来源、用途与许可

## 来源登记

用到的每个第三方素材都要在根目录 `README.md` 的"第三方资源"表里登记：来源链接、许可类型（CC0 / CC-BY / 商用免费等）。答辩时会被问。
