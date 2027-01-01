"""Send UTF-8 text to a KornTTS board and save only the PCM it returns."""
import argparse
import json
import math
import shutil
import subprocess
import sys
import struct
import time
import wave
import zlib
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from pathlib import Path

FIELDS = {
    "pitch_octaves": (-1, 1), "pitch_range": (0.5, 1.5), "formant_scale": (0.75, 1.35),
    "tilt": (-0.6, 0.6), "tilt_knee": (20, 120), "gain": (-0.5, 0.5),
}


def profile_token(path):
    obj = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(obj, dict) or obj.keys() != FIELDS.keys():
        raise ValueError(f"Expected exactly these profile fields: {', '.join(FIELDS)}")
    values = []
    for key, (low, high) in FIELDS.items():
        x = obj[key]
        if type(x) not in (int, float) or not low <= x <= high or not math.isfinite(x):
            raise ValueError(f"{key} must be between {low} and {high}")
        values.append(str(round(x * 1000)))
    return "@" + ",".join(values)


@contextmanager
def playback(rate, enabled):
    if not enabled:
        yield None
        return
    # Never stall serial reception when the device outruns the sound card.
    cmd = ["ffplay", "-nodisp", "-autoexit", "-loglevel", "error", "-probesize", "32",
           "-analyzeduration", "0", "-f", "s16le", "-ar", str(rate), "-i", "pipe:0"]
    with subprocess.Popen(cmd, stdin=subprocess.PIPE) as player:
        def send(chunk):
            try:
                player.stdin.write(chunk)
                player.stdin.flush()
            except BrokenPipeError:
                pass  # The listener can close the player while capture continues.

        with ThreadPoolExecutor(max_workers=1) as writer:
            yield lambda chunk: writer.submit(send, chunk)
        try:
            player.stdin.close()
        except BrokenPipeError:
            pass
        if player.wait():
            print("Playback stopped. The captured WAV is still available.", file=sys.stderr)


def receive(port, size):
    data = port.read(size)
    if len(data) != size:
        raise RuntimeError(f"Short USB read ({len(data)} of {size} bytes)")
    return data


def capture(port, voice, text, rate=24000, on_chunk=None):
    prefix = "16:" if rate == 16000 else ""
    request = f"{prefix}{voice} {text}".encode()
    if len(request) > 511 or any(c in text for c in "\r\n\0") or not text.strip():
        raise ValueError("Expected one nonempty line of at most 511 bytes including voice and space")
    port.reset_input_buffer()
    for _ in range(4):
        port.write(b"KORN\n")
        if port.readline().strip() == b"KORN READY":
            break
    else:
        raise RuntimeError("No KornTTS response. Check the firmware, serial port and baud rate.")
    port.reset_input_buffer()
    port.write(request + b"\n")
    header = port.readline().split()
    if len(header) != 3 or header[0] != b"KORN":
        raise RuntimeError(f"Unexpected response: {header!r}")
    actual, heap = map(int, header[1:])
    if rate != actual:
        raise RuntimeError(f"Expected {rate} Hz, board returned {actual} Hz")
    print(f"Connected at {rate} Hz, {heap} bytes free. Synthesizing on board…", flush=True)
    port.timeout = 600
    pcm = bytearray()
    start = time.monotonic()
    while True:
        size, = struct.unpack("<H", receive(port, 2))
        if not size:
            break
        if size > 512 or size % 2:
            raise RuntimeError(f"Invalid PCM packet size {size}")
        chunk = receive(port, size)
        if not pcm:
            print(f"First block after {time.monotonic() - start:.2f} s", flush=True)
        pcm.extend(chunk)
        if on_chunk:
            on_chunk(chunk)
    status = port.readline().decode().strip()
    if not status.startswith("DONE "):
        raise RuntimeError(status or "No completion record")
    _, samples, checksum, micros, free, stack = status.split()
    if not pcm or int(samples) * 2 != len(pcm) or int(checksum, 16) != zlib.crc32(pcm):
        raise RuntimeError("Sample count or CRC mismatch")
    seconds = int(samples) / rate
    elapsed = int(micros) / 1e6
    print(f"{samples} samples, CRC32 {checksum}, {seconds:.3f} s of audio in {elapsed:.3f} s "
          f"(RTF {elapsed / seconds:.2f}), minimum free heap {free} B, stack left {stack} B")
    return rate, pcm


def main():
    import serial
    from serial.tools.list_ports import comports

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="Serial port, inferred if exactly one USB device is present")
    voices = parser.add_mutually_exclusive_group()
    voices.add_argument("--voice", choices=("child", "female", "male"), default="child")
    voices.add_argument("--profile", type=Path, help="Apply a JSON voice profile to this request")
    parser.add_argument("--rate", type=int, choices=(24000, 16000), default=24000)
    parser.add_argument("--play", action="store_true", help="Stream PCM to ffplay while recording")
    parser.add_argument("text")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error("Choose a new output file")
    if args.play and not shutil.which("ffplay"):
        parser.error("--play requires ffplay from FFmpeg")
    if not args.port:
        devices = [p.device for p in comports() if p.vid is not None]
        if len(devices) != 1:
            parser.error("Choose --port from: " + (", ".join(devices) or "no USB ports detected"))
        args.port = devices[0]
    try:
        voice = profile_token(args.profile) if args.profile else args.voice
        with playback(args.rate, args.play) as on_chunk:
            with serial.Serial(args.port, 921600, timeout=1, write_timeout=3) as port:
                rate, pcm = capture(port, voice, args.text, args.rate, on_chunk)
    except (OSError, ValueError, RuntimeError) as error:
        parser.error(str(error))
    with args.output.open("xb") as f, wave.open(f, "wb") as wav:
        wav.setparams((1, 2, rate, 0, "NONE", "not compressed"))
        wav.writeframes(pcm)


if __name__ == "__main__":
    main()
