# Friend Maker S3

[简体中文](README.zh-CN.md) · [English](README.md) · [Upstream Friend Maker](https://github.com/zhouxiyu1997/friendmaker)

Friend Maker S3 turns an **ESP32-S3 N16R8** into a wired USB controller for Nintendo Switch 2. Use it to draw images in *Tomodachi Life: Living the Dream*, or use your phone as a spare controller for local multiplayer games that accept a wired controller. After setup, the ESP32-S3 talks to the console over USB and to your phone or Mac over local Wi-Fi. You can leave the computer off during play or while a saved drawing runs.

## Screenshots

These screenshots show the running Mac app and the controller view bundled in the S3 firmware, using a sample image and demo device data.

**Mac drawing workspace**

![Mac workspace showing a sunset drawing preview, drawing progress, and storage on the S3](docs/media/s3/drawing-workspace.png)

**Phone controller with a customized landscape layout**

![Landscape phone controller with two sticks, touch buttons, and Join with L + R](docs/media/s3/virtual-controller.png)

## What you need

| Item | Purpose |
| --- | --- |
| ESP32-S3 **N16R8** with a **UART** port and a native **USB / OTG** port | The supported board configuration is 16 MB flash and 8 MB PSRAM. Look for the two port labels on the board. |
| Switch 2 and dock | The native USB / OTG port connects to the Switch 2 dock with a data cable. |
| Data-capable USB cable and a computer for initial setup | Connect the board's UART port to the computer to flash it. |
| Phone with a modern browser | Opens the S3's drawing console and touch controller over Wi-Fi. |
| One existing controller and a compatible local multiplayer game | The existing controller can be Player 1. One S3 supplies one additional controller. |

The Mac installer targets Apple Silicon. The firmware can also be built and flashed using PlatformIO. The device web pages run entirely on the S3 and can open on other devices on the same network.

## 1. Flash the board

### Apple Silicon Mac

Build the S3 installer from this branch using the [build steps below](#build-from-source), then open the resulting DMG and drag **Friend Maker S3** into Applications. The local installer uses ad-hoc signing and has no Apple notarization. Review the source and build locally if macOS blocks a package downloaded from elsewhere.

1. Plug the board's **UART** port into the Mac. Disconnect its **USB / OTG** cable from the Switch 2.
2. Open **Flash firmware** in Friend Maker S3. Select the detected serial port.
3. For a blank board, select **First-time install** and confirm the bootloader and partition table can be written. For a previously flashed Friend Maker S3 with a matching layout, choose **Update existing S3**. Update mode checks the partition table and keeps Wi-Fi settings, the device key, and stored drawings.
4. Once flashing succeeds, select **Read setup key** and briefly press **RST / EN** on the board when prompted. Record the key for the next step.

### PlatformIO

With [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html) installed, run the commands below from the root of this branch. Replace the serial port with your own, such as `/dev/cu.usbserial-10` or `COM5`.

~~~sh
pio device list
pio run -d firmware/esp32 -e esp32s3_offline_switch2 -t upload --upload-port '<serial-port>'
pio device monitor --port '<serial-port>' --baud 115200
~~~

The upload target writes the bootloader, partition table, OTA metadata, and application. Use the Mac app's **Update existing S3** for a partition-checked update of an existing installation. After opening the serial monitor, tap **RST / EN** to see the setup key. Close the monitor to release the port before flashing again.

## 2. Connect the S3

1. Connect the phone to the **Nitendon S3** Wi-Fi hotspot. Its initial password is the board's individual setup key.
2. Open [http://192.168.4.1/](http://192.168.4.1/) if the setup page does not open automatically. Use the same device key to sign in.
3. For home-network use, save your **2.4 GHz Wi-Fi** settings under **Wi-Fi settings**, then reconnect the phone to that network. The Mac app can discover the board, or you can enter the IP reported on the console or UART log. Turn on **Keep the Nitendon S3 hotspot on** if you also want direct phone access at home.
4. Move the board's **USB / OTG** connection to the Switch 2 dock. Open a controller screen on the console and verify that the control page reports **USB connected**.

The web console and controller use Simplified Chinese or English. Pick **Language** in the header. Their links carry the active language to the other page. The device key can also be changed under **Wi-Fi settings** and is shared by the web console and hotspot.

## 3. Use your phone as a spare controller

1. Connect the S3 to the Switch 2 dock via the board's **USB / OTG** port.
2. On your phone, open **Virtual controller** from the drawing console and enter the device key. While connected directly to the hotspot, you can open the [controller page](http://192.168.4.1:81/gamepad) directly.
3. On the Switch 2, use your existing controller to open **Controllers → Change Grip/Order**. Register that controller in the desired order, then tap **Join with L + R** on the phone. Check that the Switch shows the S3 as a separate controller.
4. Start a same-console multiplayer game that accepts a wired controller. Use a different controller slot for the player with the phone.

Compatible mode supports the face buttons, shoulders and triggers, both sticks and stick clicks, D-pad, +/−, HOME, and Capture. Controls support simultaneous touches. Use **Edit layout** to move, resize, and hide controls. Portrait and landscape layouts are stored separately. After a temporary Wi-Fi interruption or switching away and back, the page reconnects with controls released. **Disconnect** ends the session and stops retries on that page.

One board provides **one** USB controller. Drawing and live gamepad control share it, so end the drawing or disconnect the gamepad before switching between the two. Game compatibility depends on the title and the local multiplayer mode. Touch controls on HTTP are sufficient for standard buttons and sticks. C, GL, GR, and phone motion are experimental and use Switch 2 Pro mode. Motion sensors require trusted HTTPS. NFC, controller audio, HD rumble, and wake from sleep are outside the current controller implementation. [Advanced controller and motion guide](docs/en/esp32-s3-gamepad.md)

## 4. Make and run a drawing

1. Open the in-game canvas in *Tomodachi Life: Living the Dream*. For scripts generated here, leave the cursor at the center unless the script specifies another start position.
2. On Mac, open **Drawing workspace**, connect to the S3, and import a PNG, JPEG, or WebP. On a phone, open **Generate from an image**, **Paste script**, or **Upload a .txt file** in the board's web console.
3. Choose the brush and color mode. You can use the in-game palette, generate a custom palette, or use monochrome. **Edit drawing** includes an eyedropper, fill, eraser, and rare-color replacement. **Drawing simulation** shows the order of keystrokes and strokes with playback speed controls.
4. Save the drawing to the S3, then select **Start** or tap **BOOT**. While it runs, a short BOOT press pauses or resumes. Hold BOOT for about three seconds to stop. The board can continue a drawing if Wi-Fi drops.
5. Select **Manage storage** to see and remove saved drawings. When an upload hits a capacity limit, you can select files to delete and retry the same upload. The board holds up to **32** scripts, each up to **2 MiB**, subject to free flash space. The progress display shows executed commands and elapsed drawing time, excluding pauses.

Canvas speed presets leave palette timing at the script's original speed. Check a small sample before using the experimental turbo setting on a long drawing. After an interrupted or failed run, bring the game back to the script's starting state before starting again. The project sends controller reports over USB. Switch 2 touchscreen input is outside the supported interface.

## Build from source

Clone the public **esp32-s3-offline** branch. The project source, firmware UI, and build configuration are in this checkout. The initial build downloads dependencies. Day-to-day control and drawing use the local network or the S3 hotspot.

~~~sh
git clone --branch esp32-s3-offline --single-branch https://github.com/DanZai233/friendmaker.git
cd friendmaker
~~~

### Firmware only

~~~sh
pio run -d firmware/esp32 -e esp32s3_offline_switch2
~~~

The application image is written to `firmware/esp32/.pio/build/esp32s3_offline_switch2/firmware.bin`. This is an application image for address `0x10000`. Follow the first-time flashing instructions above for a blank board. The generated firmware web assets are checked in, so this build can run with PlatformIO alone.

### Mac desktop app and installer

On Apple Silicon, install Node.js 22 or newer, Xcode Command Line Tools, and PlatformIO Core. Make sure `pio` is available on your PATH, then run the following commands.

~~~sh
npm ci
npm run check
npm run test:desktop
npm run dist:mac:s3
~~~

The final command regenerates the on-device web assets, compiles the S3 target, verifies the downloaded esptool archive, and packages the app and firmware. The DMG is under `release/s3/`. During desktop development, run `npm run ui:s3` and open the localhost URL printed by the command. After editing the mobile locale, drawing editor, or simulator, run `npm run build:s3-web` before compiling the firmware.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Flashing does not detect the board | Use the **UART** port, a data cable, and the displayed serial port. Close any serial monitor. |
| Mac cannot discover the S3 | Put both devices on the same LAN, allow macOS local network access, and try entering the S3 IP manually. |
| Phone ignores the hotspot | Keep the connection even if the phone reports no Internet, then open [192.168.4.1](http://192.168.4.1/) manually. |
| Phone says the S3 is waiting for USB | Use the **USB / OTG** port and a data cable to the dock. If it still does not appear, check **Nintendo Switch Pro Controller Wired Communication** under **System Settings → Controllers and Accessories**. [Nintendo's wired-controller settings](https://support.nintendo.com/ph/switch2/accessory/controller/switch-controller/index.html) |
| The game does not accept the phone as Player 2 | Check the console sees two controllers, and try the default compatible mode in a title with local multiplayer and support for wired controllers. |
| Drawing moves to the wrong place | Reset the canvas, initial cursor, and brush selection to the script's expected state, then retry with the default input timing. |

## Credits and license

This fork builds on [Friend Maker by zhouxiyu1997](https://github.com/zhouxiyu1997/friendmaker). The compatible USB controller descriptor is based on [Pegaiur's contribution](https://github.com/zhouxiyu1997/friendmaker/pull/79). The experimental Switch 2 Pro mode uses material from [GP2040-CE](https://github.com/OpenStickCommunity/GP2040-CE), credited in the [controller guide](docs/en/esp32-s3-gamepad.md).

The project is licensed under [GPL-3.0-or-later](LICENSE). This is an independent community project.
