# Tandem for the M-VAVE FM-1

Firmware that makes the FM-1 and an iPhone one instrument. The iPhone app makes the sound and holds everything you
play; the FM-1 is its keys, knobs, buttons, lights and second screen, over Bluetooth or a USB cable. Without the app
it shows a waiting screen.

What the two say to each other is in [docs/PROTOCOL.md](docs/PROTOCOL.md).

## Build

`./build.sh` makes `app/build/tandem.fwsc`. It needs Docker, and fetches fm1-base and the toolchain the first time.
It flashes nothing.

Installing custom firmware is at your own risk.

## Credits and licence

[MPL-2.0](LICENSE). Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal, with the patches in
`patches/`. The font is B612, under the [SIL Open Font License](app/fonts/B612-OFL.txt).

Not made or supported by M-VAVE.
