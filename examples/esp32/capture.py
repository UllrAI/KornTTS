"""Send UTF-8 text to a KornTTS board and save only the PCM it returns."""
import argparse
import struct
import time
import wave
import zlib
from pathlib import Path

import serial


def receive(port, size):
    data = port.read(size)
    if len(data) != size:
        raise RuntimeError(f"Short USB read ({len(data)} of {size} bytes)")
    return data


def capture(port, voice, text):
    request = f"{voice} {text}".encode()
    if len(request) > 511 or any(c in text for c in "\r\n\0") or not text.strip():
        raise ValueError("Expected one nonempty line of at most 511 bytes including voice and space")
    port.reset_input_buffer()
    for _ in range(4):
        port.write(b"KORN\n")
        if port.readline().strip() == b"KORN READY":
            break
    else:
        raise RuntimeError("No KornTTS response. Check the firmware and native USB port.")
    port.reset_input_buffer()
    port.write(request + b"\n")
    header = port.readline().split()
    if len(header) != 3 or header[0] != b"KORN":
        raise RuntimeError(f"Unexpected response: {header!r}")
    rate, heap = map(int, header[1:])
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
        if not pcm:
            print(f"First block after {time.monotonic() - start:.2f} s", flush=True)
        pcm.extend(receive(port, size))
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
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--voice", choices=("child", "female", "male"), default="child")
    parser.add_argument("text")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error("Choose a new output file")
    with serial.Serial(args.port, 115200, timeout=1, write_timeout=3) as port:
        rate, pcm = capture(port, args.voice, args.text)
    with args.output.open("xb") as f, wave.open(f, "wb") as wav:
        wav.setparams((1, 2, rate, 0, "NONE", "not compressed"))
        wav.writeframes(pcm)


if __name__ == "__main__":
    main()
