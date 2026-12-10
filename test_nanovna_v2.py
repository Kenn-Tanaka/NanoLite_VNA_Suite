# /// script
# requires-python = ">=3.10"
# dependencies = [
#     "pyserial",
# ]
# ///
"""Diagnostic test script for NanoVNA V2 (S-A-A-2) over USB CDC serial."""

from __future__ import annotations

import argparse
import cmath
import math
import struct
import sys
import time
from typing import Optional

import serial
from serial.tools import list_ports

DEFAULT_VID = 0x04B4
DEFAULT_PID = 0x0008
FALLBACK_PORT = "COM7"

CMD_NOP = 0x00
CMD_INDICATE = 0x0D
CMD_READ = 0x10
CMD_READFIFO = 0x18
CMD_WRITE = 0x20
CMD_WRITE2 = 0x21
CMD_WRITE8 = 0x23

REG_SWEEP_START_HZ = 0x00
REG_SWEEP_STEP_HZ = 0x10
REG_SWEEP_POINTS = 0x20
REG_VALUES_PER_FREQ = 0x22
REG_RAW_SAMPLES_MODE = 0x26
REG_VALUES_FIFO = 0x30

REG_DEVICE_VARIANT = 0xF0
REG_PROTOCOL_VERSION = 0xF1
REG_HARDWARE_REVISION = 0xF2
REG_FIRMWARE_MAJOR = 0xF3
REG_FIRMWARE_MINOR = 0xF4


def detect_port(explicit_port: Optional[str]) -> str:
    """Return the user-specified port, or auto-detect NanoVNA V2 (VID 04B4 / PID 0008)."""
    if explicit_port:
        return explicit_port
    for port in list_ports.comports():
        if port.vid == DEFAULT_VID and port.pid == DEFAULT_PID:
            return port.device
    return FALLBACK_PORT


def read_exact(ser: serial.Serial, n: int, timeout: float = 5.0) -> bytes:
    """Read exactly n bytes from serial port within timeout seconds."""
    buf = bytearray()
    deadline = time.monotonic() + timeout
    while len(buf) < n:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            break
        waiting = ser.in_waiting
        to_read = min(n - len(buf), waiting if waiting > 0 else n - len(buf))
        chunk = ser.read(to_read)
        if chunk:
            buf.extend(chunk)
        else:
            time.sleep(0.005)
    return bytes(buf)


def read_reg1(ser: serial.Serial, addr: int) -> int:
    """Read a single-byte register using READ (0x10)."""
    ser.write(bytes([CMD_READ, addr]))
    data = read_exact(ser, 1, timeout=1.0)
    if len(data) != 1:
        raise TimeoutError(f"Timeout reading register 0x{addr:02X}")
    return data[0]


def to_db_deg(num: complex, den: complex) -> tuple[float, float]:
    """Compute magnitude in dB and phase in degrees for num / den."""
    if den == 0:
        return float("nan"), float("nan")
    ratio = num / den
    mag = abs(ratio)
    db = 20.0 * math.log10(mag) if mag > 0 else float("-inf")
    deg = math.degrees(cmath.phase(ratio))
    return db, deg


def run_test(port_name: str, no_sweep: bool) -> int:
    """Run NanoVNA V2 protocol handshake, register check, and optional 11-point sweep."""
    print(f"Target port: {port_name}")
    try:
        ser = serial.Serial(port_name, baudrate=115200, timeout=0.2)
    except PermissionError as exc:
        print(f"ERROR: Port {port_name} is in use or access denied: {exc}", file=sys.stderr)
        return 2
    except serial.SerialException as exc:
        print(f"ERROR: Failed to open {port_name}: {exc}", file=sys.stderr)
        return 2

    entered_usb_mode = False
    try:
        # 1. Protocol reset
        ser.write(bytes([CMD_NOP] * 8))
        ser.flush()
        time.sleep(0.05)
        ser.reset_input_buffer()

        # 2. Handshake (INDICATE)
        ser.write(bytes([CMD_INDICATE]))
        ser.flush()
        ack = read_exact(ser, 1, timeout=1.5)
        if not ack:
            print("ERROR: INDICATE (0x0D) timed out with no response.", file=sys.stderr)
            return 3
        print(f"INDICATE (0x0D): 0x{ack[0]:02X} ({ack!r})")
        if ack != b"2":
            # Check if more bytes arrived (e.g. text protocol prompt)
            extra = ser.read(ser.in_waiting or 0)
            print(
                f"ERROR: Unexpected INDICATE response: {(ack + extra)!r} (expected b'2' / 0x32).",
                file=sys.stderr,
            )
            return 3

        # 3. Device info registers
        variant = read_reg1(ser, REG_DEVICE_VARIANT)
        proto_ver = read_reg1(ser, REG_PROTOCOL_VERSION)
        hw_rev = read_reg1(ser, REG_HARDWARE_REVISION)
        fw_major = read_reg1(ser, REG_FIRMWARE_MAJOR)
        fw_minor = read_reg1(ser, REG_FIRMWARE_MINOR)

        print(f"deviceVariant   (0xF0): 0x{variant:02X} ({variant})")
        print(f"protocolVersion (0xF1): 0x{proto_ver:02X} ({proto_ver})")
        print(f"hardwareRevision(0xF2): 0x{hw_rev:02X} ({hw_rev})")
        print(f"firmwareMajor   (0xF3): 0x{fw_major:02X} ({fw_major})")
        print(f"firmwareMinor   (0xF4): 0x{fw_minor:02X} ({fw_minor})")

        if fw_major == 0xFF:
            print("WARNING: Device is in DFU/bootloader mode (firmwareMajor == 0xFF). Skipping sweep.")
            return 0

        if no_sweep:
            print("--no-sweep specified; skipping sweep test.")
            return 0

        # 4. Quick test sweep: 11 points, 50 MHz to 150 MHz (10 MHz step)
        start_hz = 50_000_000
        step_hz = 10_000_000
        points = 11
        values_per_freq = 1

        entered_usb_mode = True
        ser.write(bytes([CMD_WRITE8, REG_SWEEP_START_HZ]) + struct.pack("<Q", start_hz))
        ser.write(bytes([CMD_WRITE8, REG_SWEEP_STEP_HZ]) + struct.pack("<Q", step_hz))
        ser.write(bytes([CMD_WRITE2, REG_SWEEP_POINTS]) + struct.pack("<H", points))
        ser.write(bytes([CMD_WRITE2, REG_VALUES_PER_FREQ]) + struct.pack("<H", values_per_freq))
        ser.write(bytes([CMD_WRITE, REG_VALUES_FIFO, 0x00]))
        ser.flush()

        ser.write(bytes([CMD_READFIFO, REG_VALUES_FIFO, points]))
        ser.flush()

        expected_bytes = points * 32
        raw_fifo = read_exact(ser, expected_bytes, timeout=5.0)
        if len(raw_fifo) != expected_bytes:
            print(
                f"ERROR: Expected {expected_bytes} FIFO bytes, got {len(raw_fifo)}.",
                file=sys.stderr,
            )
            return 4

        records = []
        for idx in range(points):
            chunk = raw_fifo[idx * 32 : (idx + 1) * 32]
            fwd0_re, fwd0_im, rev0_re, rev0_im, rev1_re, rev1_im, freq_idx = struct.unpack(
                "<6iH6x", chunk
            )
            records.append((freq_idx, fwd0_re, fwd0_im, rev0_re, rev0_im, rev1_re, rev1_im))

        records.sort(key=lambda r: r[0])

        print("\nSweep Results (uncalibrated raw):")
        print(" idx |  Freq (MHz) |     |fwd0| |  S11 (dB, deg)      |  S21 (dB, deg)")
        print("-----+-------------+------------+---------------------+--------------------")
        for freq_idx, fwd0_re, fwd0_im, rev0_re, rev0_im, rev1_re, rev1_im in records:
            freq_mhz = (start_hz + freq_idx * step_hz) / 1e6
            fwd0 = complex(fwd0_re, fwd0_im)
            rev0 = complex(rev0_re, rev0_im)
            rev1 = complex(rev1_re, rev1_im)
            fwd_mag = abs(fwd0)
            s11_db, s11_deg = to_db_deg(rev0, fwd0)
            s21_db, s21_deg = to_db_deg(rev1, fwd0)
            print(
                f" {freq_idx:3d} | {freq_mhz:11.3f} | {fwd_mag:10.1f} | "
                f"{s11_db:7.2f} dB, {s11_deg:6.1f} | {s21_db:7.2f} dB, {s21_deg:6.1f}"
            )

        freq_indices = [r[0] for r in records]
        if freq_indices != list(range(points)):
            print(f"WARNING: Unexpected freqIndex sequence: {freq_indices}", file=sys.stderr)
            return 4
        if any(abs(complex(r[1], r[2])) == 0 for r in records):
            print("WARNING: One or more sweep points had |fwd0| == 0.", file=sys.stderr)
            return 4

        return 0
    finally:
        if entered_usb_mode:
            try:
                ser.write(bytes([CMD_WRITE, REG_RAW_SAMPLES_MODE, 0x02]))
                ser.flush()
            except serial.SerialException:
                pass
        ser.close()


def main() -> int:
    parser = argparse.ArgumentParser(description="Test USB-connected NanoVNA V2")
    parser.add_argument("--port", help="Serial port (default: auto-detect VID 04B4 / PID 0008)")
    parser.add_argument("--no-sweep", action="store_true", help="Only query device/firmware info")
    args = parser.parse_args()

    port_name = detect_port(args.port)
    return run_test(port_name, args.no_sweep)


if __name__ == "__main__":
    raise SystemExit(main())
