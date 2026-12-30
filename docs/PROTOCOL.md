# Phone and FM-1: the protocol

The phone holds all state. The FM-1 sends what is touched and shows what it is told; it knows nothing about tracks,
pages or sounds. Everything is plain 3-byte channel messages, because SysEx does not reach a firmware's app over
Bluetooth on fm1-base. Channels are written 1-16; status bytes are hex.

## The link

The phone's app holds its own Bluetooth link to the BLE-MIDI service (`App/Audio/PanelLink.swift`), not through the
system's MIDI driver, which only its own dialog can pair. The FM-1 is called `FM-1 XXXX`; XXXX is the code on its
waiting screen, the last four digits of its address. The phone remembers the one picked and connects to it whenever it
is there. Holding SEL for a second on the waiting screen makes a new address and code, and restarts the FM-1. To the
phone it is then another FM-1, to be picked again. In the background, unless the sound goes on, the app lets go of it.

On a USB cable the FM-1 says everything on both. The phone goes by the cable while there is one, and lets go of Bluetooth.
It shows its page at once then, and never the way to a Bluetooth link.
By the code said on the cable it picks that FM-1 for when the cable is out. An FM-1 that answers nothing for 2 s is gone to the
phone, whatever the link says, and the phone shows the way to it again.

## FM-1 to phone

| # | Message | Meaning |
|---|---|---|
| 1 | `90 note vel` / `80 note 0` | a key; key 0 is note 53. vel is always 100 |
| 2 | `BF 20+b 127/0` | button b (plat.h `B_*`, 0-13) down / up |
| 3 | `BF 40+e 64+n` | encoder e (plat.h `EN_*`, 0-6) turned n detents |
| 4 | `BF 60 1` | hello, when the FM-1 starts or a link comes up, then every second until the phone answers |
| 5 | `BF 61 n` | batch n is taken, and those before it |
| 6 | `BF 66 1` | the next message came in through the MIDI jack, unchanged. No clock: over Bluetooth it would come in bunches |
| 7 | `BF 67 n` | MASTER's position, 0-127; the first one after hello only says where it is |
| 8 | `BF 68 n` | the battery: 0 empty to 3 full, 4 on the cable |
| 9 | `BF 62+i n` | digit i of its code, 0-15; before each hello, on USB only |

## Phone to FM-1

| # | Message | Meaning |
|---|---|---|
| 1 | `9F 53+k v` | key k's light, see below |
| 2 | `9E b v` | button b's light, 0 for one without a function now; 14 is PLAY's second, green one |
| 3 | `BF 0 1` | the answer to hello: the FM-1 forgets what it was told, and everything follows |
| 4 | `BF 0 0` | still here, sent as a batch after 0.5 s without anything else to say |
| 5 | `BF 2 n` | the screen's colour, 0-7 of those below, 8 white |
| 6 | `BF 3 n` | ends a batch of at most 16 messages; n counts 1-127 |
| 7 | `BF 4 n` | what the screen has: 0 the knobs, 1 the grid, 2 a recording, 3 the tuner. Another one clears the hits |
| 8 | `BF 5 n` | 0 not recording, 1 armed, 2 recording |
| 9 | `BF 7 n` | the screen's brightness in quarters, 1-4; it stays when the phone goes. The phone only says 4: at 1 the FM-1's buttons stopped working, why is not known |
| 10 | `BF 8 n` | how far the recording is, 0-127 round its ring |
| 11 | `BF 9 n` | the beats that ring is cut into, or 32 more than its bars if there are over 32 |
| 12 | `BF 24 n` | the output's peak: 127 is full scale, 2 less for each dB under it |
| 13 | `BF 25 n` | 1: the line of what is so now is about something wrong, and red |
| 14 | `BF 26 n` | the knob a hand is on, 0-3; 4 none. Its ring is thicker and its value brighter |
| 15 | `BF 27 n` | how far off the output's note is: 64 is on it, 1 more for each cent above |
| 16 | `BF 28+i n` | where knob i stands, 0-127 |
| 17 | `BF 32+i n` | knob i's dial: 0 none, 1 from its beginning, 2 from its middle, else one more than the options it has |
| 18 | `BF 48+4t+r n` | the clip of track t in row r of those in view: 0 none, 1 rests, 2 plays, 3 waits for its bar |
| 19 | `BF 80+t n` | how far the clip of track t is, 0-127 |
| 20 | `BF 88+t n` | track t: 1 muted, 2 over full scale, 4 the selected one, 64 there is no such track; added up, and 8 for each step of its colour |
| 21 | `AD ch vel` | a hit: 1-8 of that track, 9 a new bar, 10 another beat |
| 22 | `BE f 0` | begins text field f |
| 23 | `EE c1 c2` | adds two characters to it (ASCII 32-126; c2 0: none) |
| 24 | `BE 127 f` | ends field f: it is shown now, whole |

A light: 0 off, 1 faint, 2 half, 3 bright; `16 + a + 4b` goes smoothly between a and b of those, once a second; 32 is
bright and breathes; 64-127 any brightness. The FM-1 fades from one to the next by itself.

The FM-1 has room for 64 messages and drops the rest without a word, as when it draws or has just started. So at most 3
batches are on their way at a time; one not taken within a second is lost, and the phone sends everything again.

The FM-1 ignores everything before the answer to its hello. After 2.5 s without a word from the phone it goes back to
its waiting screen and says hello again: iOS can keep a Bluetooth link up after the app has died.

| # | Field | Text, 16 characters at most |
|---|---|---|
| 1 | 1 | what a recording's number counts |
| 2 | 2 | that number, the bars or beats left; "--" free |
| 3 | 3-6 | the knobs' names |
| 4 | 7-10 | their values this moment; empty: the knob does nothing |
| 5 | 11-14 | their units |
| 6 | 15 | the note the output plays, "A2"; empty for a chord or noise |
| 7 | 16 | what is so now and good to know, "ARP  OCT +1" or "BASS CLIPS". A low battery the FM-1 adds itself |

The colours, 0-7: FF4A1C, E6FF00, 00D9FF, FF2E94, 4DFF6B, B387FF, FFFFFF, FFB000. The phone paces what it sends.
