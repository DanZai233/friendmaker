# ESP32-S3 离线绘画

适用硬件为 Switch 2 和 ESP32-S3 N16R8。开发板要能通过一个 USB 口访问 UART，并通过另一个 USB 口访问原生 USB。以下步骤以 Switch 2 底座为例。

## 本地编译和刷入

在仓库根目录运行以下命令。首次编译需要联网下载 PlatformIO 依赖。

```sh
pio run -d firmware/esp32 -e esp32s3_offline_switch2
```

将开发板的 **UART** 口连到电脑，用 `pio device list` 查找对应的串口。将命令中的 `<串口>` 替换为实际端口，例如 macOS 的 `/dev/cu.usbserial-0001` 或 Windows 的 `COM5`。

```sh
pio run -d firmware/esp32 -e esp32s3_offline_switch2 -t upload --upload-port '<串口>'
pio device monitor --port '<串口>' --baud 115200
```

如果打开监视器时错过了开机日志，短按一次开发板的 **RST / EN**。串口会打印 `Device key and hotspot password`。保存这一串设备密钥，配网和网页控制会用到。

预编译的合并镜像包含启动加载器、分区表和应用，可用 esptool 从地址 `0x0` 刷入。合并镜像适合首次安装，它会覆盖现有的配网信息和图纸选择。后续更新可使用上面的 PlatformIO 刷写命令。

```sh
python -m esptool --chip esp32s3 --port '<串口>' write_flash 0x0 friendmaker-s3-switch2-n16r8.bin
```

## 配网和连接 Switch 2

1. 电脑或手机连上串口显示的 `FriendMaker-xxxx` 热点，密码使用设备密钥。在浏览器打开 `http://192.168.4.1` 并输入同一密钥。
2. 若想在家里的局域网上使用，在「Wi-Fi 设置」保存 **2.4 GHz** Wi-Fi。记下串口输出的新 IP。电脑和手机切回同一局域网后，用该 IP 打开控制台。想继续连开发板热点也可以跳过这一步。
3. 将开发板的 **USB / OTG** 原生 USB 口用数据线接到 Switch 2 底座。打开 Switch 2 的手柄测试或更改握法页面，在 S3 网页展开「有线手柄测试」，测试 L+R、A 和方向键。确认 A 和方向各自正确，再进入游戏。

设备网页的「Wi-Fi 设置」也可以更新设备密钥。新密钥同时用于网页、Friend Maker 上传和配网热点，支持 8 至 32 位英文字母、数字、下划线和连字符。

## macOS 客户端

Apple 芯片 Mac 可以安装 `Friend Maker S3.app`。打开 DMG 后，将应用拖入「应用程序」。这个本地构建使用临时签名，未经过 Apple 公证。

如需自行打包，在仓库根目录运行 `npm ci`，再运行 `npm run dist:mac:s3`。DMG 会生成在 `release/s3/`。S3 客户端有独立的应用名称和数据目录，可以与原版同时安装。

## 上传和绘画

打开 Friend Maker S3。使用源码时，可在仓库根目录执行 `npm ci` 和 `npm run ui:dev`，再打开终端显示的本地地址。按原来流程处理图片并生成脚本，然后展开脚本面板里的 **ESP32-S3 无线离线绘画**。填入板子 IP 和设备密钥，点击「上传到 S3」。也可点击「下载脚本」，在设备网页上传导出的 `.txt`。

手机可以直接打开 S3 控制台，在「图纸」下任选一种方式：

- 「从图片生成」支持 PNG、JPEG 和 WebP，可选图案大小、笔刷和配色。预览后点「保存到 S3」。原图在手机浏览器里处理，生成后只上传脚本。
- 「粘贴脚本」可以直接粘贴 Friend Maker 里的绘画指令，再保存到 S3。
- 「上传 .txt 文件」可以继续使用已经导出的脚本。

手机生成默认按 256 × 256 的游戏画布建模，图案大小控制居中图案的最长边。图片工具已经随固件提供，直连热点时也可使用。改动共享的绘图算法后，可用 `npm run build:s3-web` 重新生成固件内置的网页脚本。

新上传的图纸会保存到 Flash 并被选中。设备网页可以切换和删除图纸，每张上限 2 MiB。开始前在游戏里进入绘画画布，将光标放到脚本要求的起点。Friend Maker 默认从画布中心开始。

| 操作 | 网页控制 | BOOT 键 |
| --- | --- | --- |
| 开始 | 点击「开始」 | 待机时短按 |
| 暂停与继续 | 点击对应按钮 | 绘制或暂停时短按 |
| 停止 | 点击「停止」 | 长按约 3 秒 |

运行时 Wi-Fi 断开仍会继续，进度来自板端已执行的指令数。USB 断开会结束任务。重新通电后保留脚本和选中的图纸，绘画需要重新手动开始。停止或中途失败后，请先在 Switch 将画布恢复到脚本要求的起始状态。

手机也可以从设备网页打开 [虚拟手柄](esp32-s3-gamepad.md)，用触控按键和双摇杆操作 Switch 2。

## 首次验收

1. 使用单色小图纸，在 Switch 上检查画点、横竖移动和方向。
2. 用 BOOT 开始，确认网页显示进度。断开电脑 Wi-Fi，再用 BOOT 暂停、继续和停止。
3. 重启 S3，确认图纸仍在。随后测试官方色、自定义色和不同笔刷。可在 Friend Maker 调整时序后重新生成并上传。

USB HID 报告描述符参考 Pegaiur 的 [Friend Maker PR #79](https://github.com/zhouxiyu1997/friendmaker/pull/79)。
