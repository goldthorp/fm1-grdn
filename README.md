# fm1-grdn

GRDN-1 is a new visual firmware for the M-VAVE FM-1. It adds a garden-themed UI layer on top of
AMB-1, preserving AMB-1's sound engine and audio behavior. GRDN-1 changes the screen and control
presentation; it does not replace the sound design.

![GRDN-1's garden art screen](docs/img/grdn-garden.png) ![GRDN-1's controls menu](docs/img/grdn-menu.png) ![GRDN-1's art-screen knob levels](docs/img/grdn-levels.png)

- **Try it in your browser**: build the emulator locally with `./build.sh --web`, then serve
  `app/build/emu/` (for example, `python3 -m http.server 8765 --directory app/build/emu`)
- **Use it on a phone or desktop**: run `sh web/app/build.sh`, then
  `python3 -m http.server 8765 --directory app/build/app`. Open `http://localhost:8765` on this
  computer, or use your computer's LAN address on a phone (for example `http://192.168.1.10:8765`).
  Audio needs a tap to begin and HTTPS or localhost (plain HTTP LAN addresses can show the layout but
  cannot play audio). HTTPS is also needed for offline installation on a public address.
- **Deploy the standalone web app**: the [web Pages workflow](.github/workflows/web-pages.yml) builds and
  publishes it separately from the firmware site. See [BUILDING.md](BUILDING.md#publishing-the-standalone-web-app).
- **Install it**: build `app/build/grdn-1.fwsc` and use the command-line installer described in
  [BUILDING.md](BUILDING.md)
- **Read the manual**: [docs/MANUAL.md](docs/MANUAL.md)

Installing firmware is at your own risk. An FM-1 that fails to start twice comes up in safe mode,
where the command-line installer can reach it.

## In short

| | |
|---|---|
| Keys | The scale: each key adds its note or takes it out |
| PLAY · REC · EDIT | Grow / rest · freeze · the next chord; on the menu, EDIT opens MORE |
| HOME · ENV · ARP · LFO · SEQ · FX · GLO | Open the pages in Classic mode; in Default mode, open the controls menu |
| SELECT | In Default mode, open Main or Setup from the art screen and move through menu pages; in Classic mode, move through pages |
| SEL | In Default mode, open or close the controls menu; with GLO held, switch between Default and Classic |
| ALGORITHM · PRESETS | The mode · the piece (sixteen of them) |
| OCT− / OCT+ | The bells' octave |
| SAVE | Saves; held, puts the piece back to its recipe |

Hold any button for a second and a card says what it does.

The **MORE** menu adds page guides, a sleep timer, Lights Out mode, art-screen knob macros and
piece renaming/reset. Hold EDIT on a page to see its guide until EDIT is released. In MORE, HOME
goes back and GLO returns to the art screen (switching to Default mode if necessary).

GRDN-1 preserves AMB-1's [FM-1 Screen Reader](https://charlesvestal.github.io/fm1-reader/) support,
including the page and its knobs, a knob's value as it turns, the piece, the chord as it moves, and
what each button did.

The [manual](docs/MANUAL.md) has the rest.

## Building and testing

GRDN-1 is an app on [fm1-base](https://github.com/charlesvestal/fm1-base), with its source included in
`base/`. The toolchain and prerequisites are in [BUILDING.md](BUILDING.md):

```
sh tests/run_tests.sh                                  # the instrument, the app in a simulator, the web builds
./build.sh                                             # app/build/grdn-1.fwsc
python3 base/tools/fm1_install.py app/build/grdn-1.fwsc # install it over USB
```

`app/build/host/amb_host SCRIPT OUTDIR` runs the whole app on a computer from a script
(`tests/scenarios/*.amb`), with audio and screenshots coming out. `./build.sh --web` builds the same code for the
browser (the emulator); `web/app/build.sh` builds the engine alone into a standalone web app for phone and desktop.
It includes themed pixel artwork for all sixteen pieces, touch controls, themes and a sleep timer. It stores settings in
the browser and can be installed where the browser supports web apps; it does not connect to a physical FM-1.
The artwork responds to the music: each scene uses the pad, bell, bass and pulse activity to move its own
visual elements; Moonlit's lake reflects the moon and ripples with the music, with dark borders defining its shore, Deep Rest's cat sits up when not playing and sleeps peacefully when it plays, and Lullaby's crib sits beneath a mobile in a bedroom. Soft Rain shows a cozy coffee shop overlooking a drizzly city at night; a woman stands by the table and occasionally sips her coffee while music plays, a man reads nearby, rain starts gradually, and when playback stops, the coffee stops steaming and existing raindrops finish falling without new ones.
Dusk has a sunset and birds that fly between trees and settle when playback stops; Dreamscape shows scattered flowers beneath a blue, purple and pink sky, where petals fall and collect while music plays. Stillwater's marsh stays calm while its frogs hop, and First Light's single garden flower grows and blooms while music plays.
On phones the artwork fills the screen and changes with each piece. Swipe left or right to change pieces,
or use the top dropdown. Tap the artwork or **Edit** to open the scrollable accordion: Scale and notes come
first, followed by Main, Pad, Bells, Bass, Pulse, Space and Setup. **Next** closes the current section and
opens the next; manually opened sections can stay open together. **Keys** is a quick keyboard toggle.
Hold the artwork to show **Turn screen off**. The app goes completely black and wakes on any tap.
This blacks out the app, not the phone's hardware backlight; it asks the browser to keep the screen awake
while black when supported. Closing the tab or app can still stop playback.

## Credits

GRDN-1's visual layer is built on AMB-1's sound engine and audio behavior. All credit for the
generative sound, synthesis, sequencing, effects and sound design belongs to the makers of AMB-1,
including its author, Charles Vestal. AMB-1's idea comes from Brian Eno's generative music:
*Music for Airports*' tape loops of unequal length and the echo chain of *Discreet Music*. Its
reverb is Jon Dattorro's plate ("Effect Design, Part 1", JAES 1997), as in
[FoMni-1](https://github.com/charlesvestal/fm1-fomni); its Euclidean rhythms are Godfried
Toussaint's reading of Bjorklund's algorithm. GRDN-1 is built on
[fm1-base](https://github.com/charlesvestal/fm1-base) and [felucca-bsp](https://github.com/hugelton/felucca-bsp),
from [Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita (Hügelton Instruments). The idea of running
FM-1 firmware in the browser comes from [Groove OS](https://www.groove-os.com/). MPL-2.0 (0.9 and earlier:
GPL-3.0-only); see [LICENSING.md](LICENSING.md).

M-VAVE and FM-1 are trademarks of their owners. GRDN-1 and AMB-1 are not affiliated with M-VAVE,
Brian Eno or Hügelton Instruments.
