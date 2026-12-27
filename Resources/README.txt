灶台小队 · 同济校园食堂

siping.png    四平路校门与国立柱版画，选关时显示。
jiading.png   嘉定校区图书馆与水面版画，选关时显示。
canteen.png   4 × 4 分格的食材、工位、四道菜和校园图标。
chefs.png     两位原创厨师的四向站立和迈步姿态。
counters.png  原料箱、切配台、炉灶、装盘台、出餐口、回收桶和备料台。
ingredients.png  切好、煮熟、烧焦的食材和场景装饰。
旧版的 bowls.png 与 tongji.png 保留在源仓库，v1.0.0 试玩包不使用。
audio/        22 个 OGG：20 个自生成动作音效 + 1 个 CC0 奖励音 + 1 条 CC-BY 背景音乐；来源见 docs/音频素材来源.md。

本项目用于课程演示。校园版画和图标的 SVG 原稿位于 docs/art。
厨师、柜台和食材使用 Blender 正交渲染，建模程序见 tools/render_kitchen.py。
图集索引见 Classes/ui/Widgets.cpp 和 KitchenBoard.cpp。
Windows 请将 Resources 与 StoveSquad.exe 放在同一级目录。Android 由 Gradle 打包为 assets。
