# esp32-holo-badge

把一块 ESP32 圆屏变成镭射吧唧。倾斜时，光、影子和前后层次跟着你动；摇一摇，亮粉像雪花球一样飘落。

![示例图：先倾斜，再摇一摇](docs/images/example.gif)

[English](README.md)

**原理一句话：** 芯片不算光影。电脑先把画面从 63 个角度渲染好，徽章按当前倾斜找出最近的 3 张混合，再叠上实时亮粉，每秒 60 次。

真机实测 60 帧（徽章静止时），用的是整理成这个仓库之前的版本。**整理后的版本还没在徽章上跑过**，在电脑上对比，画面和动作的计算结果与实测版本完全一致。

## 没有徽章也能先看效果

需要 Python 3.11 以上和一个 C 编译器（Mac 上装了 Xcode 命令行工具就有）。预览跑的就是徽章上的 C 代码，看到什么，徽章上就是什么。

```bash
pip install -r requirements.txt
python3 pipeline/render.py art/example build/views.bin
python3 tools/preview.py build/views.bin build/preview.gif
```

## 装进徽章

适用于 Sugar At / 谷仓 SDGOODS 圆屏徽章：ESP32-S3、8MB PSRAM、32MB 闪存。

> **会抹掉原来的启动器和所有应用。** 一定先备份。恢复只要一条标准命令（[方法](docs/lessons.md#going-back-to-the-original-software)），但还没有实际试过。

先装好 [ESP-IDF 5.5.4](https://docs.espressif.com/projects/esp-idf/zh_CN/v5.5.4/esp32s3/get-started/) 并在终端里激活。徽章停在主页，用能传数据的 USB 线连接。

```bash
python3 tools/flash.py backup
cd firmware && idf.py build && cd ..
python3 tools/flash.py write build/views.bin
python3 tools/flash.py log
```

## 换成自己的图

最少准备两张：背景透明的原图，以及一张用纯色标出头发、衣服、皮肤等部位的图。再加一张 Blender 做的高度图，立体感会更好。做法见 [Make your own](docs/make-your-own.md)。

用 Claude Code 的话，打开这个文件夹，说"用这张图做一枚吧唧"，`.claude/skills` 里的 skill 会带着它一步步做。

## 更多

- [How it works](docs/how-it-works.md)：每一层光是怎么来的，芯片每一帧在做什么
- [Lessons](docs/lessons.md)：踩过的坑，以及怎么恢复原系统

许可证是 Apache-2.0。屏幕和传感器驱动来自 [SDGOODS](https://github.com/SDGOODS/SDGOODS-ESP32S3) 和 [Sugarat 开发套件](https://github.com/suoyousheng-bot/sugarat-sdgoods)，详见 [NOTICE](NOTICE)。本项目与两者没有隶属关系。
