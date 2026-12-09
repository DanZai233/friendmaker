# Friend Maker S3

[English](README.md) · [简体中文](README.zh-CN.md) · [上游 Friend Maker](https://github.com/zhouxiyu1997/friendmaker)

Friend Maker S3 把一块 **ESP32-S3 N16R8** 变成 Switch 2 的有线 USB 手柄。它可以在《朋友收集：梦想生活》中自动绘画，也能让手机充当备用手柄，用于支持同机多人和有线手柄的游戏。配置好后，S3 通过 USB 连 Switch 2，手机和 Mac 通过 Wi-Fi 控制。板内绘画和手机手柄在日常使用时都无需电脑留在旁边。

## 运行截图

截图来自运行中的 Mac 客户端和 S3 固件内置的虚拟手柄页，使用示例图案和演示设备数据。

**Mac 绘图工作台**

![Mac 工作台显示落日图案预览、绘画进度和 S3 板内空间](docs/media/s3/drawing-workspace.png)

**自定义横屏布局的手机虚拟手柄**

![手机虚拟手柄的双摇杆、触控按键和 L 加 R 加入按钮](docs/media/s3/virtual-controller.png)

## 需要准备

| 硬件 | 用途 |
| --- | --- |
| 双 Type-C 口的 ESP32-S3 **N16R8** | 16 MB Flash、8 MB PSRAM。一个口是 **UART**，另一个是 **USB / OTG**。 |
| Switch 2 和底座 | 用数据线把 S3 的原生 USB / OTG 口接到底座。 |
| 支持数据传输的 USB 线和电脑 | 用电脑从板子的 UART 口刷写固件。 |
| 有现代浏览器的手机 | 使用板子自带的绘画控制页和虚拟手柄。 |
| 已有手柄及支持同机多人的游戏 | 现有手柄可作为玩家一。每块 S3 提供一个额外的手柄。 |

桌面安装包面向 Apple 芯片 Mac。其他电脑也可以用 PlatformIO 自行编译和刷写，并通过浏览器访问板子的控制页。

## 刷写 S3 固件

### Mac 客户端

按下方[源码构建](#源码构建)步骤生成 DMG，然后把 **Friend Maker S3** 拖进「应用程序」。本地构建使用临时签名，未经过 Apple 公证。

1. 将开发板的 **UART** 口连到 Mac，拔掉连接 Switch 2 的 **USB / OTG** 线。
2. 在客户端打开「刷写固件」，选择检测到的 USB 串口。
3. 新板选「首次刷入」，确认可写入启动程序和分区表。已刷有这套固件的板子选「更新现有 S3」。该模式核对分区表，再只更新应用分区，保留 Wi-Fi、密钥和图纸。
4. 刷写成功后点击「读取配网密钥」，在提示时短按开发板的 **RST / EN**，保存读到的密钥。

### PlatformIO

安装 [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)，然后在本分支的仓库根目录运行。将串口替换成当前的实际端口。

~~~sh
pio device list
pio run -d firmware/esp32 -e esp32s3_offline_switch2 -t upload --upload-port '<串口>'
pio device monitor --port '<串口>' --baud 115200
~~~

上述上传目标会写入启动加载器、分区表、OTA 数据和应用。更新已有板子时，可用 Mac 客户端的「更新现有 S3」先验证分区。打开串口监视器后，短按 **RST / EN** 获取密钥。再次刷写前先关闭串口监视器。

## 连接 Wi-Fi 和 Switch 2

1. 手机连接 **Nitendon S3** 热点，密码为这块板子的设备密钥。
2. 若系统没有弹出配网页，打开 [http://192.168.4.1/](http://192.168.4.1/)，用同一个密钥登录。
3. 在「Wi-Fi 设置」保存家里 **2.4 GHz** Wi-Fi。Mac 和手机切回同一局域网后，可以自动搜索设备或手动输入板子 IP。需要同时保留直连入口时，勾选「家里有 Wi-Fi 时也开启 Nitendon S3 热点」。
4. 用数据线将 S3 的 **USB / OTG** 口接到 Switch 2 底座。在 Switch 手柄界面确认识别，板子控制页会显示 USB 已连接。

Mac 工作台、S3 控制页和手机虚拟手柄均可在顶部切换简体中文与 English。「Wi-Fi 设置」可更新设备密钥，同一个密钥用于网页登录和热点。

## 用手机当备用手柄

1. 在手机打开「虚拟手柄」，输入设备密钥。若手机直连热点，也可以直接打开 [虚拟手柄页](http://192.168.4.1:81/gamepad)。
2. 用已有手柄在 Switch 2 打开「手柄 → 更改握法／顺序」，先按需要的顺序连接现有手柄。
3. 在手机上点 **「L + R 加入」**，确认 Switch 2 显示了第二个独立手柄。进入支持同机多人和有线手柄的游戏，为使用手机的玩家分配相应的手柄。
4. 在「编辑布局」可以拖动按键，或修改位置、大小和可见性。横屏、竖屏分别保存。

兼容模式支持常用按键、双摇杆、L3/R3 和多点触控。临时断线或切回页面时会释放输入并尝试重连。点「断开」会结束当前会话并停止重连。每块 S3 占一个手柄位，绘画和手机手柄共用这个位。不同游戏和多人模式对手柄的要求各有差异。

C、GL、GR 和手机体感属于实验功能，需要开启 Switch 2 Pro 实验模式。手机传感器还需要浏览器信任板子的 HTTPS。当前支持范围见[虚拟手柄和体感说明](docs/esp32-s3-gamepad.md)。

## 转换、编辑和绘画

1. 在 Switch 2 上进入《朋友收集：梦想生活》的画布。默认生成的脚本从画布中心开始，具体以图纸要求为准。
2. 在 Mac 的「绘图工作台」导入 PNG、JPEG 或 WebP。手机也可以在板子网页直接选图生成、粘贴脚本或上传 TXT 文件。
3. 选择笔刷、颜色数量和配色模式。可使用游戏色盘、自定义多色或单色。「编辑图纸」有吸色、橡皮、填色和少量色替换。「绘画模拟」可倍速查看下笔、换色及路径。
4. 把脚本保存到 S3，再点「开始」或短按 **BOOT**。绘画中短按暂停或继续，长按约 3 秒停止。Wi-Fi 断开时，已开始的绘画仍可继续。
5. 在「清理图纸」查看板内列表和文件大小。容量不足时可勾选旧图纸删除，再重试本次上传。当前最多 **32 张**，单张最多 **2 MiB**，并受可用空间限制。绘画进度按执行指令数计算，用时扣除暂停。

快档只调整画布时序，换色仍用脚本原时序。新图纸可以先用小样确认路径和配色。停止或失败后，将画布、光标和笔刷恢复到脚本要求的初始状态，再开始。

## 源码构建

~~~sh
git clone --branch esp32-s3-offline --single-branch https://github.com/DanZai233/friendmaker.git
cd friendmaker
~~~

### 只编译固件

~~~sh
pio run -d firmware/esp32 -e esp32s3_offline_switch2
~~~

应用镜像路径是 **firmware/esp32/.pio/build/esp32s3_offline_switch2/firmware.bin**，对应地址 **0x10000**。空白板子按首次刷入流程处理。仓库已包含生成好的内置网页资源，单独编译固件时使用 PlatformIO 即可。

### 编译和打包 Mac 客户端

在 Apple 芯片 Mac 上安装 Node.js 22 或以上、Xcode Command Line Tools 和 PlatformIO Core，并确保终端可以调用 pio。

~~~sh
npm ci
npm run check
npm run test:desktop
npm run dist:mac:s3
~~~

首次构建会下载工具链和依赖。打包会生成固件网页资源、编译 S3 固件、校验 esptool 并打包进客户端。DMG 在 **release/s3/**。开发时可以运行 **npm run ui:s3** 并打开终端输出的本机地址。改动手机端使用的翻译、图纸编辑器或模拟器后，运行 **npm run build:s3-web** 更新固件内置资源。

## 常见问题

| 现象 | 怎么检查 |
| --- | --- |
| 刷写时找不到串口 | 确认电脑连接的是 **UART** 口、线材支持数据，且其他串口监视器已退出。 |
| 客户端发现不到板子 | 确认 Mac 和 S3 在同一局域网，允许本地网络访问，或填入板子 IP。 |
| 手机连热点后没有跳转 | 保持连接，在浏览器手动打开 [192.168.4.1](http://192.168.4.1/)。 |
| 手机手柄显示等待 USB | 检查 S3 的 **USB / OTG** 口和 Switch 2 底座连接。若仍无法识别，在「设置 → 手柄与配件」检查 Nintendo Switch Pro 手柄的有线通信设置。 [任天堂有线手柄说明](https://support.nintendo.com/ph/switch2/accessory/controller/switch-controller/index.html) |
| 游戏不接受第二个手柄 | 在主机确认已注册两个独立手柄，再查看游戏支持的同机多人模式和手柄类型。 |
| 光标或图案走偏 | 恢复画布、光标和笔刷的初始状态，使用默认时序重试。 |

## 来源与许可

项目基于 [zhouxiyu1997 的 Friend Maker](https://github.com/zhouxiyu1997/friendmaker)。兼容 USB 手柄描述符基于 [Pegaiur 的贡献](https://github.com/zhouxiyu1997/friendmaker/pull/79)。实验性 Switch 2 Pro 模式使用了 [GP2040-CE](https://github.com/OpenStickCommunity/GP2040-CE) 的资料，详见[虚拟手柄说明](docs/esp32-s3-gamepad.md)。

源码使用 [GPL-3.0-or-later](LICENSE)。这是一个独立的社区项目。
