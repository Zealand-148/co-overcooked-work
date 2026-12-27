灶台小队 · 同济校园食堂

siping.png    四平路校门与国立柱版画，选关时显示。
jiading.png   嘉定校区图书馆与水面版画，选关时显示。
canteen.png   4 × 4 分格的食材、工位、四道菜和校园图标。
spring-floor.png、autumn-floor.png    四平路和嘉定的像素厨房、档口与排队区背景。
pixelchef.png   4 × 4 图集，蓝、橙厨师各有四向站立与迈步帧。
devices.png     4 × 4 设备图集，含调理台、炒锅、电饭煲、蒸笼、饮料机和烤箱。
dishes.png      5 × 5 菜品及原料图集，前十二格对应 RecipeId。
旧版 bowls、tongji、chefs、counters、ingredients 图集保留在源码仓库，Windows 试玩包未使用。
audio/        22 个 OGG：20 个自生成动作音效 + 1 个 CC0 奖励音 + 1 条 CC-BY 背景音乐；来源见 docs/音频素材来源.md。

本项目用于课程演示。校园版画和图标的 SVG 原稿位于 docs/art。
新版场景和图集使用内置图像生成工具辅助绘制，说明见 docs/美术与素材.md。
图集索引见 Classes/ui/Widgets.cpp 和 KitchenBoard.cpp。
Windows 请将 Resources 与 StoveSquad.exe 放在同一级目录。Android 由 Gradle 打包为 assets。
