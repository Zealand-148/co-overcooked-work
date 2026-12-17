# 资源目录说明

本游戏所有可见图形均由 Cocos2d-x 的 DrawNode / Label / LayerColor 在运行时程序化绘制，
不依赖外部图片或字体文件，因此此目录没有二进制素材。

保留本目录是为了让 Android Gradle 的 assets 目录始终存在（sourceSets.main.assets.srcDirs
指向 `Resources`）。请勿删除本文件，否则空目录不会被 Git 跟踪。
