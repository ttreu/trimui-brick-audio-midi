# Synth

**This is a test program, not an instrument for musicians.** It was made to find out whether the TrimUI Brick can be played with a keyboard without noticeable delay, and how clean the outputs sound. The sounds are simple and there is no way to save your own.

Plug a MIDI keyboard into the bottom USB-C port and play. The sound comes out of a USB sound card on the top port, or out of the Brick itself. Port switching, tested hardware and known problems are described in the [main README](../README.md).

![List of settings on the left, wave, keyboard and measurements on the right](screenshot.png)

- Eight sounds: Warm pad, Soft keys, Bass, Lead, Strings, Pluck, Organ, Bell
- Up to 16 notes at once, Bass and Lead play one note at a time
- Filter, resonance, attack, release and reverb for every sound
- Pitch wheel, modulation and sustain pedal
- A limiter turns big chords down instead of bending the wave

## Install

Copy the folder `synth/package/Synth` to the folder `Apps` on the SD card (stock firmware). Back up the card first.

## Use

| Button | What it does |
|---|---|
| D-pad up/down | choose a line |
| D-pad left/right (hold to keep going) | change the value |
| L1 / R1 | previous / next sound |
| A B X Y | four notes, without a keyboard |
| Select | all notes off |
| Menu | quit |

**Before you plug in a charger, unplug the keyboard and quit the app.** The bottom port puts out power while a keyboard is connected.

**Output** chooses between the outputs of the USB sound card (*Interface Headphones*, *Interface Out*) and the Brick. A newly plugged in sound card is used at once. When it is unplugged, the sound moves to the Brick.

**Response** sets the buffer: very fast (5 ms), fast (11 ms), safe (21 ms), very safe (64 ms). If it crackles, choose a safer one.

**Key to sound** is the time from the arrival of a note to the sound, calculated in the app, without the keyboard and the converter. Measured on the Brick: 13 ms in one session and 6 ms with *very fast*, both through the CB5. **Dropouts** counts gaps, **Load** shows how busy the processor is, up to about 13 % with full chords.

The app writes only to its own folder: `log.txt`, `log-before.txt`, `report.txt`, `settings.txt`, `usb-role.txt`.

If the Brick starts with a USB sound card plugged in, the stock firmware leaves its own sound chip half set up (`DAC volume` 0, `Headphone Volume` 3) and the Brick is very quiet. Synth then sets the usual values (160 and 1) until the next restart.

## Build

Needs the same tools as [Audio-Test](../audio-test#build) and shares some of its files, so keep both folders next to each other. Run this in the folder `synth`:

```sh
IMG=your-image ./build.sh      # builds package/Synth/synth
IMG=your-image ./test/run.sh   # sound, output and keyboard tests with a pretend sound card
```

Desktop version, arrow keys and A S D F:

```sh
clang $(sdl2-config --cflags) src/main.c src/out_demo.c -o synth-demo $(sdl2-config --libs) && ./synth-demo
```
