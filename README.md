# Audio and MIDI for the TrimUI Brick

Turn the TrimUI Brick (TG3040) into a small music machine: **record and play audio through a USB sound card, and play it with a MIDI keyboard, both at the same time**. It runs on the stock firmware, **with no hub, no custom firmware and no kernel changes**.

- **Top USB-C port:** USB sound card, here a Cubilux CB5 with line in, two microphone inputs and a headphone output.
- **Bottom USB-C port:** MIDI keyboard, here an Arturia KeyStep. This port is normally used for charging, but it can also be a **USB host**.

This repository contains **Audio-Test**, a small app that shows incoming audio and MIDI, plays test tones, records, and switches the bottom port by itself when a keyboard is plugged in.

![TrimUI Brick with a Cubilux CB5 on the top port and an Arturia KeyStep on the bottom port, music comes from a TP-7](setup.jpg)

![Audio-Test on the demo signals: USB input 2, keyboard connected to the bottom port, MIDI note shown](screenshot.png)

*Screenshot from the desktop demo with made-up signals.*

## What was tested

Tested on 1 January 2027 on one TrimUI Brick, stock firmware 1.1.1, kernel `4.9.191 #866`:

| Setup | Result |
|---|---|
| Arturia KeyStep 32 on the **top** port | works, notes arrive |
| Arturia KeyStep 32 on the **bottom** port, powered by the Brick | works after switching the port |
| Cubilux CB5 audio interface on top **and** KeyStep at the bottom | works, audio and MIDI arrive at the same time |
| Playing test tones on the CB5 headphone output while notes arrive from the KeyStep | works, left and right |
| Starting the Brick with both already connected | works, the keyboard is found once the port is switched |
| Noticing the keyboard and switching the bottom port by itself, and back after unplugging | works |
| Charging at the bottom while the app is open and no keyboard is plugged in | works, the music on top keeps running |
| Unplugging and plugging in the keyboard while music comes in on top | works, the music keeps running and the input stays the same |

Not tested yet: other keyboards, battery life, the Brick Pro and other firmwares. I did not find an earlier report of this working on the standard Brick. If you know one, please open an issue.

## How it works

The stock kernel already has everything that is needed:

- The device tree describes the bottom port as OTG (`usb_port_type = <2>` on `usbc0`).
- The host drivers for this port (`ehci0`, `ohci0`), USB audio and USB MIDI are built in.
- The power chip supplies 5 V to the connected device (`axp2202-drivevbus`). The kernel turns this on by itself when the port changes its role.

The port only has to change its role. As root:

```sh
echo usb_host   > /sys/devices/platform/soc/usbc0/otg_role   # keyboard
echo usb_device > /sys/devices/platform/soc/usbc0/otg_role   # charging, the default
```

On the tested Brick the first command was enough: `ehci0` and `ohci0` started, `axp2202-drivevbus` went from `disabled` to `enabled`, and the second command undid both.

The app runs [`usb-role.sh`](package/Audio-Test/usb-role.sh), which adds a check for incoming power and a fallback for kernels that switch differently (not needed here, so untested on a device). Nothing is written to the firmware. After a reboot the port is back to its default.

To find out whether a keyboard is plugged in, the app reads register `e7` of the power chip AXP2202 (`/sys/kernel/debug/regmap/6-0034/registers`, read only). Measured with the KeyStep: the low digit is `6` while it is plugged in, in both roles, `3` with a charger, and it changes between `1` and `4` when nothing is plugged in. Before switching, the app also checks that no power comes in. The KeyStep was connected with its USB-A cable and a USB-C adapter, as in the photo. Other cables may look different to the chip.

The MIDI keyboard then shows up as `/dev/snd/midiC*D*`. The bottom port is controller `5101000`, the top port `5200000`.

> [!WARNING]
> **While the port is in host mode, do not connect a charger or a computer to it.** The port puts out 5 V itself. **Audio-Test switches to host mode by itself when a keyboard is plugged in.** After unplugging it, wait until **Bottom port** says **Ready** before you plug in a charger. You cannot charge the Brick while the bottom port is in use. Everything here is at your own risk.

> [!NOTE]
> Do not read the files `usb_host`, `usb_device` and `usb_null` in the same folder out of curiosity. On Allwinner kernels, [reading them can already switch the port](https://blog.csdn.net/qq_31986405/article/details/125969414).

## Install

1. Back up your SD card.
2. Copy the folder `package/Audio-Test` to the folder `Apps` on the SD card (stock firmware).
3. Start the Brick and open **Audio-Test** under Apps.

On a Mac, compare the files after ejecting and reinserting the card. Overwriting existing files once left two of them incomplete here.

## Use

D-pad: select and change. A: start. Menu: quit.

**Keyboard on the bottom port**

1. Plug in the keyboard and open the app. The app notices the keyboard, switches the bottom port after a few seconds and **Bottom port** says **Keyboard connected**. You can also plug it in later.
2. Play. The note appears under **MIDI**.
3. Unplug the keyboard. After a few seconds **Bottom port** says **Ready**: the port no longer puts out power and takes a keyboard or a charger.

To charge while the app is open, unplug the keyboard and wait until it says **Ready**. Only then plug in the charger. Pressing A on **Bottom port** switches by hand. This is only needed if the power chip cannot be read.

**Audio**

- **Input**: level meters for every input of the USB adapter and for the built-in microphone. On the CB5, LINE is *USB input 2*.
- **Left tone / Right tone**: test tones on the selected output.
- **Record 5 seconds, play back**: records the input and plays it.

The app writes `report.txt`, `log.txt`, `usb-info.txt`, `usb-role.txt`, `device-tree.dtb` and `recording-*.wav` to its own folder. They help with troubleshooting. Look through them before you share them, `usb-info.txt` contains details about your device.

**Left and right swapped on the Brick:** if the Brick starts with the CB5 plugged in, the CB5 becomes sound card 0 and the built-in chip card 1. The switch `DAC Swap` of the built-in chip was then on, and left and right were swapped on the speakers and on the headphone jack of the Brick. Without the CB5 at startup it was off. Audio-Test turns it off until the next restart. Checked on the Brick: left and right are then correct. The CB5 itself is not affected.

**Known problem:** the built-in microphone does not open yet (`Invalid argument`).

## Build

Needs Docker and the SDL2 headers on the host (`sdl2-config`). The Docker image must be arm64 Linux with `gcc`, `binutils`, `libasound2-dev` and the sanitizer libraries, for example based on `debian:bookworm`.

```sh
IMG=your-image ./build.sh      # builds package/Audio-Test/audiotest
IMG=your-image ./test/run.sh   # audio, MIDI and port switch tests with fake devices
```

Desktop demo with made-up signals:

```sh
clang $(sdl2-config --cflags) src/main.c src/audio_demo.c -o audiotest-demo $(sdl2-config --libs) && ./audiotest-demo
```

The font in `src/font.h` is made from [DejaVu Sans](https://dejavu-fonts.github.io/).

## License

[MIT](LICENSE)

## Thanks

These projects document the Brick and made this much easier:

- [Trimui-Brick-Resources](https://github.com/sydilaxe/Trimui-Brick-Resources)
- [BrickAggregat](https://github.com/70b185/BrickAggregat)
- [brick-sdk](https://github.com/vuksavic/brick-sdk)
- [ZyperOS, pull request 766](https://github.com/tarikbc/ZyperOS/pull/766), which worked out the same idea for its own kernel

Idea and testing on the device: Thomas Treu. Code and documentation were written with [Claude Code](https://claude.com/claude-code).
