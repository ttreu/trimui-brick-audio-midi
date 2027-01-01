# Sampler

**This is a test program, not an instrument for musicians.** It was made to find out whether the TrimUI Brick can record through a USB sound card and play the recording with a keyboard, while sound comes out of the same card.

Record a sound or load a WAV file, choose a part of it and play it at different pitches with a MIDI keyboard on the bottom USB-C port. Port switching, tested hardware and known problems are described in the [main README](../README.md).

![Waveform with start and end, a close-up of the start, and the list of settings](screenshot.png)

- Records up to one minute in stereo. Every recording is saved at once as a WAV file
- Hear the input while you record
- Start and end in the waveform, with a close-up of the edge
- Plays while held, as a loop with a soft transition, or always to the end
- Up to 16 notes at once, filter, resonance, attack, release and reverb
- Three example sounds, made with the app's own sound engine

## Install

Copy the folder `sampler/package/Sampler` to the folder `Apps` on the SD card (stock firmware). Back up the card first.

## Use

| Button | What it does |
|---|---|
| D-pad up/down | choose a line |
| D-pad left/right (hold to keep going) | change the value |
| L1 / R1 | previous / next sample |
| Start | start and stop recording |
| A | listen: always the original pitch. On *Record* and *Save cut* it does what the line says |
| B Y X | three higher notes |
| Select | all notes off, modulation and pitch wheel back to zero |
| Menu | quit |

**Before you plug in a charger, unplug the keyboard and quit the app.** The bottom port puts out power while a keyboard is connected.

**Input:** on the CB5, *USB input 2* is the line input, 1 and 3 are the microphone inputs. The built-in microphone did not open in Audio-Test, so it will probably not work here either.

**Monitor** lets you hear the input on the lines *Input*, *Record* and *Monitor* and while recording.

**Left and right are opposite** appears when both sides cancel each other out. Usually a plug is not all the way in, or the cable has no ground contact. It sounds hollow and everything in the middle is missing.

**Pitch:** the key C4 (MIDI note 60) plays the original pitch, unless you move it.

**Save cut** writes the chosen part to a new file. The app never overwrites or deletes a sound.

**Your own samples:** put WAV files into `Apps/Sampler/samples`, 8 to 32 bit, 4 to 192 kHz. Only the first minute (at 48 kHz) is loaded. The settings of each sample are kept in a small text file next to it.

The app writes only to its own folder: the recordings, `log.txt`, `report.txt`, `settings.txt`, `usb-role.txt`.

## Build

Needs the same tools as [Audio-Test](../audio-test#build) and shares files with both other apps, so keep the three folders next to each other. Run this in the folder `sampler`:

```sh
IMG=your-image ./build.sh      # builds package/Sampler/sampler
IMG=your-image ./test/run.sh   # sound, file and monitoring tests
```

Desktop version with made-up inputs, arrow keys, A S D F, space to record. Start it in a folder that contains `samples`:

```sh
clang $(sdl2-config --cflags) src/main.c src/demo.c -o package/Sampler/sampler-demo $(sdl2-config --libs) && cd package/Sampler && ./sampler-demo
```
