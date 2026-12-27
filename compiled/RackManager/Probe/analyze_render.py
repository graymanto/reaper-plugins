#!/usr/bin/env python3
"""Measure how closely a RackProbe render switches on the tempo grid.

Each render holds a 1 kHz tone that should be audible on even steps and silent on
odd steps, counted from the start of the render. For every on/off edge the script
reports how far it landed from the grid, in samples and milliseconds.

    python3 analyze_render.py --bpm 120 --step 0.25 renders/*.wav
"""
import argparse
import struct
import sys
from pathlib import Path

SILENT_RUN = 16  # zero samples needed before a gap counts as "off"


def read_wav(path):
    """Return (sample_rate, first-channel samples as floats). Handles PCM and float WAV."""
    data = Path(path).read_bytes()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("not a WAV file")
    pos, fmt, frames = 12, None, None
    while pos + 8 <= len(data):
        tag, size = data[pos:pos + 4], struct.unpack_from("<I", data, pos + 4)[0]
        body = data[pos + 8:pos + 8 + size]
        if tag == b"fmt ":
            fmt = struct.unpack_from("<HHIIHH", body)
            if fmt[0] == 0xFFFE:  # WAVE_FORMAT_EXTENSIBLE: real format is in the sub-format GUID
                fmt = (struct.unpack_from("<H", body, 24)[0],) + fmt[1:]
        elif tag == b"data":
            frames = body
        pos += 8 + size + (size & 1)
    if fmt is None or frames is None:
        raise ValueError("missing fmt or data chunk")
    code, channels, rate, _, align, bits = fmt
    width = bits // 8
    samples = []
    for offset in range(0, len(frames) - align + 1, align):
        raw = frames[offset:offset + width]
        if code == 3 and bits == 32:
            samples.append(struct.unpack("<f", raw)[0])
        elif code == 3 and bits == 64:
            samples.append(struct.unpack("<d", raw)[0])
        elif code == 1 and bits == 16:
            samples.append(struct.unpack("<h", raw)[0] / 32768)
        elif code == 1 and bits == 24:
            samples.append(int.from_bytes(raw, "little", signed=True) / 8388608)
        elif code == 1 and bits == 32:
            samples.append(struct.unpack("<i", raw)[0] / 2147483648)
        else:
            raise ValueError(f"unsupported WAV format {code}, {bits} bit")
    return rate, samples


def edges(samples):
    """Return [(sample_index, 'on'|'off')] for every switch between tone and silence."""
    found, on, zeros = [], False, 0
    for i, x in enumerate(samples):
        if abs(x) > 1e-6:
            if not on:
                found.append((i, "on"))
                on = True
            zeros = 0
        else:
            zeros += 1
            if on and zeros == SILENT_RUN:
                found.append((i - SILENT_RUN + 1, "off"))
                on = False
    return found


def analyse(path, bpm, step_ppq):
    rate, samples = read_wav(path)
    step = step_ppq * 60 / bpm * rate
    results = edges(samples)
    offsets, wrong = [], 0
    for index, kind in results:
        k = round(index / step)
        if (k % 2 == 0) != (kind == "on"):
            wrong += 1
        offsets.append(index - k * step)
    expected = int(len(samples) / step)
    print(f"\n{Path(path).name}: {rate} Hz, {len(samples) / rate:.2f} s, step {step:.1f} samples")
    if not offsets:
        print("  No switching found. The link did not move the bypass (or the track was silent).")
        return
    lo, hi = min(offsets), max(offsets)
    mean = sum(offsets) / len(offsets)
    ms = 1000 / rate
    print(f"  edges found {len(offsets)} of about {expected}; wrong polarity {wrong}")
    print(f"  offset from grid: min {lo:+.0f}  mean {mean:+.1f}  max {hi:+.0f} samples"
          f"  ({lo * ms:+.2f} / {mean * ms:+.2f} / {hi * ms:+.2f} ms)")
    print("  first edges: " + ", ".join(f"{kind}@{index}({index - round(index / step) * step:+.0f})"
                                        for index, kind in results[:6]))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="+")
    parser.add_argument("--bpm", type=float, default=120)
    parser.add_argument("--step", type=float, default=0.25, help="step length in quarter notes (1/16 = 0.25)")
    args = parser.parse_args()
    for path in args.files:
        try:
            analyse(path, args.bpm, args.step)
        except (OSError, ValueError) as error:
            print(f"\n{path}: {error}", file=sys.stderr)


if __name__ == "__main__":
    main()
