# 手机虚拟手柄

[English](en/esp32-s3-gamepad.md)

将 S3 的原生 USB 口连接 Switch 2。手机和 S3 连到同一个 Wi-Fi，或者用手机直连 S3 热点。打开原来的 Friend Maker S3 控制台，点「虚拟手柄」，输入设备密钥。直连热点时手柄页是 `http://192.168.4.1:81/gamepad`。

## 加入同机多人游戏

在 Switch 2 打开「手柄 → 更改握法／顺序」。登记现有手柄后，在手机点「L + R 加入」，确认主机显示两个独立手柄。每块 S3 提供一个额外的有线手柄，具体游戏和模式需要支持同机多人和有线手柄。

## 触控和布局

- 默认兼容模式支持 A/B/X/Y、L/R、ZL/ZR、＋/－、HOME、截图、方向键、双模拟摇杆和 L3/R3。
- 可以同时按多个键或操作两根摇杆。离开页面、断线或停止发送输入时，S3 会释放按键并让摇杆回中。短时断线或切回页面时会自动尝试重连，点「断开」可以结束当前会话。
- 「编辑布局」支持拖动各个控件、修改位置和大小、隐藏按钮及恢复默认布局。横屏和竖屏布局分别保存在当前浏览器和访问地址下。建议在打算使用的 HTTP 或 HTTPS 页面上编辑。
- 控制器与绘画任务共用同一个 USB 手柄。退出虚拟手柄连接后，可以继续用网页或 BOOT 开始绘画。

## Switch 2 Pro 实验模式和体感

在「体感和手柄模式」中选择「试用 Switch 2 Pro 模式」。板子会重启。打开 Switch 2 的手柄页面重新识别设备。如果主机未识别，可以在手机手柄页再次切换回兼容模式。Pro 模式实现了发送 C、GL、GR 和原生体感报告。Switch 2 对这一模式的实机识别、按键分配及体感方向需要逐项验证。

手机浏览器要求可信 HTTPS 才能读取运动传感器。触控按键和双摇杆在 HTTP 下也能使用。

1. 在手柄页点「下载本机证书」，保存这块 S3 生成的本地证书。证书的私钥留在板上。
2. 将证书安装并设为受信任。iPhone 安装下载的描述文件后，在「设置 → 通用 → 关于本机 → 证书信任设置」对这块板子的证书开启完全信任。Android 的菜单名称因品牌而异，一般在系统安全设置里从文件安装 CA 证书。
3. 回到手柄页，点「打开 HTTPS 手柄」，连接后点「开启手机体感」，同意浏览器权限。把手机放稳，再点「校准陀螺仪」。可在页面调整灵敏度。

板子签发的 HTTPS 证书包含当前家庭 Wi-Fi 地址和热点地址 `192.168.4.1`。切换 IP 后板子会重新签发服务端证书，手机可以继续使用原有 CA。HTTPS 证书有效期从固件编译日期计算，超过期限需更新固件。此版本未实现官方手柄的 NFC、USB 音频、HD 震动和休眠唤醒。

## 协议参考

USB 描述符和校准表来自 [GP2040-CE 的 Switch 2 Pro 实现](https://github.com/OpenStickCommunity/GP2040-CE/tree/main/src/drivers/switch2pro)，见 [MIT 许可](licenses/GP2040-CE-MIT.txt)。运动报告格式参考 [PicoSwitch2 的原生运动文档](https://github.com/notsosaelin/PicoSwitch2/blob/main/docs/switch2/report-0x09-motion.md) 和 [Switch 2 Controller Research 的 HID 报告说明](https://github.com/ndeadly/switch2_controller_research/blob/master/hid_reports.md)。
