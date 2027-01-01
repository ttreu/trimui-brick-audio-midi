# Audio-Test

Shows incoming audio and MIDI, plays test tones, records, and switches the bottom USB-C port of the TrimUI Brick by itself when a keyboard is plugged in. What was tested and how the port switch works is described in the [main README](../README.md).

![Audio-Test on the demo signals: USB input 2, keyboard connected to the bottom port, MIDI note shown](screenshot.png)

*Screenshot from the desktop demo with made-up signals.*

## Install

1. Back up your SD card.
2. Copy the folder `audio-test/package/Audio-Test` to the folder `Apps` on the SD card (stock firmware).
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

On the CB5, **Interface Headphones** is the headphone jack and **Interface Out** the OUT jack.

**Known problem:** the built-in microphone does not open yet (`Invalid argument`).

## Build

Needs Docker and the SDL2 headers on the host (`sdl2-config`). The Docker image must be arm64 Linux with `gcc`, `binutils`, `libasound2-dev` and the sanitizer libraries, for example based on `debian:bookworm`.

Run this in the folder `audio-test`:

```sh
IMG=your-image ./build.sh      # builds package/Audio-Test/audiotest
IMG=your-image ./test/run.sh   # audio, MIDI and port switch tests with fake devices
```

Desktop demo with made-up signals:

```sh
clang $(sdl2-config --cflags) src/main.c src/audio_demo.c -o audiotest-demo $(sdl2-config --libs) && ./audiotest-demo
```

The font in `src/font.h` is made from [DejaVu Sans](https://dejavu-fonts.github.io/).
