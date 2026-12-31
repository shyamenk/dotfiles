#!/usr/bin/env python3
"""Records the voice guide into share/voice/ from share/voice/script.json.

Run it after changing a step's words on screen (Main.qml and en.json) and the
matching line in script.json. It needs only uv and a Piper voice model; the
app itself needs neither, because the recordings are compiled into it.

    scripts/make_voice.py --model ~/.cache/piper/en_GB-jenny_dioco-medium.onnx

It paces the words like a meditation guide: slow speech, each phrase spoken on
its own, a breath of silence after a comma and a longer one after a sentence.
"""

import argparse
import array
import json
import os
import pathlib
import re
import sys
import wave

ROOT = pathlib.Path(__file__).resolve().parent.parent
VOICE = ROOT / "share" / "voice"

try:
    from piper_tts import PiperVoice, SynthesisConfig
except ImportError:
    # Piper isn't installed here; run again inside uv's throwaway environment.
    if os.environ.get("NSDR_VOICE_REEXEC"):
        sys.exit("piper-tts could not be imported")
    os.environ["NSDR_VOICE_REEXEC"] = "1"
    os.execvp("uvx", ["uvx", "--from", "piper-tts", "python", __file__, *sys.argv[1:]])


def phrases(text: str):
    """Splits text into (phrase, pause kind) at commas and sentence ends."""
    for match in re.finditer(r"[^,.;!?]+[,.;!?]?", text):
        phrase = match.group().strip()
        if not phrase:
            continue
        mark = phrase[-1]
        yield phrase, "comma" if mark in ",;" else "sentence"


def fade(samples: array.array, rate: int) -> None:
    """Fades a phrase's last 40 ms, so a cut never clicks."""
    n = min(len(samples), rate * 40 // 1000)
    for i in range(n):
        samples[-n + i] = int(samples[-n + i] * (1 - i / n))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--model", required=True, help="Piper .onnx voice model")
    parser.add_argument("--length-scale", type=float, default=1.8, help="above 1 is slower; this voice is fast at 1")
    parser.add_argument("--comma-pause", type=float, default=1.0, help="seconds after a comma")
    parser.add_argument("--sentence-pause", type=float, default=2.8, help="seconds after a sentence")
    parser.add_argument("--only", help="record just this file, e.g. step3.wav")
    args = parser.parse_args()

    voice = PiperVoice.load(args.model)
    rate = voice.config.sample_rate
    config = SynthesisConfig(length_scale=args.length_scale, noise_scale=0.45, noise_w_scale=0.5)

    for line in json.loads((VOICE / "script.json").read_text()):
        if args.only and line["file"] != args.only:
            continue
        out = VOICE / line["file"]
        print(f"recording {out.name}", file=sys.stderr)
        audio = array.array("h", [0] * (rate // 4))  # a quarter second to settle in
        parts = list(phrases(line["text"]))
        for i, (phrase, kind) in enumerate(parts):
            spoken = array.array("h")
            for chunk in voice.synthesize(phrase, syn_config=config):
                spoken.frombytes(chunk.audio_int16_bytes)
            fade(spoken, rate)
            audio.extend(spoken)
            if i + 1 < len(parts):
                pause = args.comma_pause if kind == "comma" else args.sentence_pause
                audio.extend([0] * int(rate * pause))
        audio.extend([0] * (rate // 2))
        with wave.open(str(out), "wb") as wav:
            wav.setnchannels(1)
            wav.setsampwidth(2)
            wav.setframerate(rate)
            wav.writeframes(audio.tobytes())
    return 0


if __name__ == "__main__":
    sys.exit(main())
