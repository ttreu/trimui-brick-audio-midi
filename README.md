# Audio and MIDI for the TrimUI Brick

Turn the TrimUI Brick (TG3040) into a small music machine: **connect a USB sound card and a MIDI keyboard at the same time and play**. It runs on the stock firmware, **with no hub, no custom firmware and no kernel changes**.

- **Top USB-C port:** USB sound card, here a Cubilux CB5 with line in, two microphone inputs and two outputs.
- **Bottom USB-C port:** MIDI keyboard, here an Arturia KeyStep. This port is normally used for charging, but it can also be a **USB host**.

| App | What it does |
|---|---|
| [**Synth**](synth) | simple test synth, played with the keyboard, to check delay and sound quality |
| [**Sampler**](sampler) | records a sound, cuts it and plays it with the keyboard |
| [**Audio-Test**](audio-test) | shows incoming audio and MIDI, plays test tones, records |

![TrimUI Brick with a Cubilux CB5 on the top port and an Arturia KeyStep on the bottom port, music comes from a TP-7](setup.jpg)

**Synth**

![Synth on the desktop: list of settings, wave, keyboard and measurements](synth/screenshot.png)

**Sampler**

![Sampler on the desktop: waveform with start and end, close-up and list of settings](sampler/screenshot.png)

**Audio-Test**

![Audio-Test on the demo signals: USB input 2, keyboard connected to the bottom port, MIDI note shown](audio-test/screenshot.png)

*Screenshots from the desktop versions, Audio-Test with made-up signals.*

All three apps are **for testing only**. They are not meant as instruments for musicians, they show what the hardware can do.

## Install

1. Back up your SD card.
2. Copy the folders `synth/package/Synth`, `sampler/package/Sampler` and `audio-test/package/Audio-Test` to the folder `Apps` on the SD card (stock firmware).
3. Start the Brick and open the app under Apps.

On a Mac, compare the files after ejecting and reinserting the card. Overwriting existing files once left two of them incomplete here.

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
| Playing Synth with the KeyStep through the CB5 | works, without noticeable delay |
| Unplugging the CB5 while Synth is running, and plugging it in again | works, the sound moves to the Brick and back |
| Recording from the line input of the CB5 with Sampler and hearing it at the same time through its headphone output | works, clean stereo |
| Playing the recording with the KeyStep | works, no dropouts in the two sessions so far, processor load 6 % |

Not tested yet: other keyboards, battery life, the Brick Pro and other firmwares. I did not find an earlier report of this working on the standard Brick. If you know one, please open an issue.

## Known problems

- **The headphone jack of the CB5 clicks** at the start of the first note after about a second of silence. It does the same on a Mac, so it is not the Brick. Its OUT jack does not click. Most likely the headphone output goes to sleep when it is quiet and clicks when it wakes up, but this is not confirmed. Other sample rates, a lower device volume, keeping the input open and quiet noise did not solve it. Only an added tone did, and I did not want a hidden tone in the signal. If you know a setting for this chip (`0bda:4f26`), please open an issue.
- **Chords sound slightly distorted on the headphone jack of the Brick**, even when played quietly. The same chords are clean through the CB5.
- **Synth has occasional dropouts:** 6 in one session with the smallest buffer, 3 in the latest one, none in others. The latest 3 all came right after the start, before the keyboard was found, and none while playing. The cause is not confirmed yet.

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

All apps run [`usb-role.sh`](audio-test/package/Audio-Test/usb-role.sh), which adds a check for incoming power and a fallback for kernels that switch differently (not needed here, so untested on a device). Nothing is written to the firmware. After a reboot the port is back to its default.

To find out whether a keyboard is plugged in, the apps read register `e7` of the power chip AXP2202 (`/sys/kernel/debug/regmap/6-0034/registers`, read only). Measured with the KeyStep: the low digit is `6` while it is plugged in, in both roles, `3` with a charger, and it changes between `1` and `4` when nothing is plugged in. Before switching, they also check that no power comes in. The KeyStep was connected with its USB-A cable and a USB-C adapter, as in the photo. Other cables may look different to the chip.

The MIDI keyboard then shows up as `/dev/snd/midiC*D*`. The bottom port is controller `5101000`, the top port `5200000`.

> [!WARNING]
> **While the port is in host mode, do not connect a charger or a computer to it.** The port puts out 5 V itself. **All three apps switch to host mode by themselves when a keyboard is plugged in.** Before you plug in a charger, unplug the keyboard and quit the app, or wait until **Bottom port** says **Ready** in Audio-Test. You cannot charge the Brick while the bottom port is in use. Everything here is at your own risk.

> [!NOTE]
> Do not read the files `usb_host`, `usb_device` and `usb_null` in the same folder out of curiosity. On Allwinner kernels, [reading them can already switch the port](https://blog.csdn.net/qq_31986405/article/details/125969414).

## License

[MIT](LICENSE). The font is made from [DejaVu Sans](https://dejavu-fonts.github.io/).

## Thanks

These projects document the Brick and made this much easier:

- [Trimui-Brick-Resources](https://github.com/sydilaxe/Trimui-Brick-Resources)
- [BrickAggregat](https://github.com/70b185/BrickAggregat)
- [brick-sdk](https://github.com/vuksavic/brick-sdk)
- [ZyperOS, pull request 766](https://github.com/tarikbc/ZyperOS/pull/766), which worked out the same idea for its own kernel

Idea and testing on the device: Thomas Treu. Code and documentation were written with [Claude Code](https://claude.com/claude-code).
