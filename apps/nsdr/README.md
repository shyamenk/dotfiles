# NSDR

![NSDR](docs/screenshot.png)

A guided ten-minute **Non-Sleep Deep Rest** session for Omarchy, after Dr. Andrew
Huberman's protocol. Eight steps take you from settling in, through calming breaths and a
slow spotlight body scan, to waking up gently. A singing-bowl bell marks each new step,
then a calm voice slowly reads its instructions aloud, so you can follow along with your eyes closed. Subtle
background music (a warm drone over soft surf) plays underneath and steps back while the
voice speaks. Three bells mean you're done.

The orb breathes four seconds in, six out; on the steps that ask for calming breaths it
tells you when. The app follows the Omarchy theme, rounding and language live.

## Shortcuts

| Key | Action |
| --- | --- |
| Space | Begin, pause or resume |
| → / N | Next step |
| ← / P | Previous step |
| R | Start over |
| M | Mute or unmute everything |
| V | Voice guide on or off |
| B | Background music on or off |
| ↑ / ↓ | Volume |
| ? | Show or hide the shortcuts |
| Q | Quit |

Click a step in the sidebar to jump to it.

## Build

```sh
bin/build      # cmake into build/
bin/test       # build, then run the tests offscreen
cmake --install build --prefix ~/.local   # add it to the app launcher
```

Needs Qt 6 (base, declarative, multimedia, svg, wayland) and CMake. The music and bells
are synthesized at run time.

## The voice

The voice guide is recorded with [Piper](https://github.com/OHF-Voice/piper1-gpl)
(voice: `en_GB-jenny_dioco-medium`) and compiled into the binary, so the app needs no
speech engine. The lines are in `share/voice/script.json` and match the instructions on
screen. The script paces them like a meditation guide: half-speed speech, each phrase on
its own, a second of silence after a comma and nearly three after a sentence.
After changing a step's text, update its line and record again:

```sh
scripts/make_voice.py --model ~/.cache/piper/en_GB-jenny_dioco-medium.onnx [--only step3.wav]
```

The voice speaks English whatever language the window is in.

## Credits

Voice: "Jenny" by Dioco, through the Piper `en_GB-jenny_dioco-medium` model. Protocol:
Dr. Andrew Huberman's 10-minute NSDR (https://www.youtube.com/watch?v=KHIbgSN2qAU).
