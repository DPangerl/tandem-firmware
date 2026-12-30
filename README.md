# Tandem for the M-VAVE FM-1

Firmware that makes the FM-1 and an iPhone one instrument. The iPhone app makes the sound and holds everything you
play; the FM-1 is its keys, knobs, buttons, lights and second screen, over Bluetooth or a USB cable. Without the app
it only shows its start screen.

**The app is not out yet, it is coming soon.** More on [tandem.dpangerl.de](https://tandem.dpangerl.de).

![Four knobs of an electric piano on the FM-1's screen](docs/card.png)

What the two say to each other is in [docs/PROTOCOL.md](docs/PROTOCOL.md).

## Install

From [The Firmware Hub](https://thefirmwarehub.com/), over the official firmware or any other. The same page brings the
official firmware back. Tandem makes no sound of its own and does not read projects or sounds of other firmwares.

Installing custom firmware is at your own risk.

## Build

`./build.sh` makes `app/build/tandem.fwsc`. It needs Docker, and fetches fm1-base and the toolchain the first time.
It flashes nothing.

## Credits and licence

[MPL-2.0](LICENSE). Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal, with the patches in
`patches/`. Fonts: B612, under the [SIL Open Font License](app/fonts/B612-OFL.txt). The Bluetooth stack has parts under
Apache-2.0 and BSD-2-Clause, the texts are in [LICENSES](LICENSES).

Not made or supported by M-VAVE.
