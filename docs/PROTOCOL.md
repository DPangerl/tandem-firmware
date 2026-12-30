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
| 4 | `BF 2 n` | the screen's colour, 0-7 of those below, 8 white |
| 5 | `BF 5 n` | 0 not recording, 1 armed, 2 recording |
| 7 | `BE f 0` | begins text field f |
| 8 | `EE c1 c2` | adds two characters to it (ASCII 32-126; c2 0: none) |
| 9 | `BE 127 f` | ends field f: it is shown now, whole |
| 10 | `BF 0 1` | the answer to hello: the FM-1 forgets what it was told, and everything follows |
| 11 | `BF 0 0` | still here, sent as a batch after 0.5 s without anything else to say |
| 12 | `BF 3 n` | ends a batch of at most 16 messages; n counts 1-127 |
| 14 | `BF 7 n` | the screen's brightness in quarters, 1-4; it stays when the phone goes. The phone only says 4: at 1 the FM-1's buttons stopped working, why is not known |
| 16 | `BF 4 n` | what the screen has: 0 the knobs, or the track's wave where there are none, 1 the output's wave, 2 its spectrum, 3 its loudness, 4 the notes that come in, 5 the lens, 6 a recording, 7 the tuner, 8 the level, 9 the notes ARP plays in a circle, 10 the last hit, 11 the envelope of the last note, 12 a hit before and after the compressor, 13 a mix as it goes into its filter, 14 the notes beside their pitch, 15 grains, 16 the tunnel all tracks fly through. Another one clears the curves and the notes |
| 3 | `BF 8 n` | how far the recording is, 0-127 round its ring, or the note in its envelope |
| 6 | `BF 9 n` | what of the lens is kept: 0 both sides, 1 what comes after its middle, 2 what comes before |
| 15 | `BF 10 n` | where across the lens the grid is, 1-127, 64 the middle; 0 none. While recording the beats its ring is cut into, or 32 more than its bars if there are over 32 |
| 30 | `BF 11 n` | 1: the spectrum is three octaves wide, around what the knob is on, or the lens has a wave as one line of 128 points; clears the curves |
| 32 | `BF 14 n` | how fast the tunnel is: half the tempo, 0 while the song is stopped |
| 33 | `BF 15 n` | how loud the bass of the whole mix is: the tunnel widens with it |
| 31 | `BF 12 n`, `BF 13 n` | the notes held in the circle, a bit each: C to F, F# to B |
| 17 | `BF 24 n` | the output's peak: 127 is full scale, 2 less for each dB under it |
| 18 | `BF 25 n` | what is wrong with it: 1 over full scale, 2 the sides cancel out, 4 mostly under 45 Hz; added up |
| 19 | `BF 26 n` | the knob a hand is on, 0-3: its value has all of the screen, or stands large in the lens, the tuner and the level; 4 none. In the lens the one that sets it |
| 24 | `BF 27 n` | how far off the output's note is: 64 is on it, 1 more for each cent above |
| 25 | `BF 28+i n` | where knob i stands, 0-127 |
| 26 | `BF 32+i n` | knob i's dial: 0 none, 1 from its beginning, 2 from its middle, else one more than the options it has |
| 20 | `BD 0 0` | begins a curve |
| 21 | `ED p q` | two more of its 64 points, 0-127 from the picture's foot to its top |
| 22 | `BD 1 k` | shows it: 0 is what is heard, 1 what was before the knob was turned. In the lens 0 is the left and 1 the right half of a line if `BF 11` is 1, else, as of a hit, 0 is the highest and 1 the lowest; beside an effect or the compressor 1 is what went in, beside an envelope the note before; of the level 0 is how far right and 1 how far up the two sides are, 64 the middle. Of a mix the filter gives way over 32 to either side of 64. Of the notes each has two points, 21 at most: where it is, 64 on its pitch, 30 more for 50 cents, 63 for two octaves, and how loud, 0 none. Of the grains each has three, 21 at most: how far to the right, 64 the middle, how high, 64 as it was recorded and 21 an octave, and how loud, 0 none |
| 23 | `BD 2 k` | takes curve k away |
| 27 | `9D note vel` | the selected track sounds a note of the keys or of other gear; vel 0 lets go. Sent in their order, before all else |
| 28 | `AD ch vel` | a note came in on channel ch, whoever plays it; 16 is the keys. In the tunnel a ring as loud: ch is one more than its colour, 9 a new bar's white. While recording 9 and 10 are the beat, 9 a bar's first |
| 29 | `BD 3 0` | takes the notes away |

A light: 0 off, 1 faint, 2 half, 3 bright; `16 + a + 4b` goes smoothly between a and b of those, once a second; 32 is
bright and breathes; 64-127 any brightness. The FM-1 fades from one to the next by itself.

The FM-1 has room for 64 messages and drops the rest without a word, as when it draws or has just started. So at most 3
batches are on their way at a time; one not taken within a second is lost, and the phone sends everything again.

The FM-1 ignores everything before the answer to its hello. After 2.5 s without a word from the phone it goes back to
its waiting screen and says hello again: iOS can keep a Bluetooth link up after the app has died.

| # | Field | Longest | Text |
|---|---|---|---|
| 1 | 1 | 12 | the title: the patch, what the lens is on, or what a recording's number counts |
| 2 | 2 | 2 | a recording's number, the bars or beats left; "--" free |
| 3 | 3-6 | 8 | the knobs' names; empty where the phone has them |
| 4 | 7-10 | 8 | their values this moment; empty: the knob does nothing |
| 5 | 11-14 | 6 | their units |
| 6 | 15 | 6 | the tempo, "120.0" |
| 7 | 16 | 4 | the note the output plays, "A2"; empty for a chord or noise |
| 8 | 17 | 5 | the output's peak in dB, "-6.2" |

A curve only goes out when nothing else has to, up to 20 a second. Two that changed at once go one behind the other, so they are of one moment.

The colours, 0-7: FF4A1C, E6FF00, 00D9FF, FF2E94, 4DFF6B, B387FF, FFFFFF, FFB000. The phone paces what it sends.
