# /// script
# requires-python = ">=3.10"
# dependencies = [
#     "pyserial",
# ]
# ///
"""Windows-compatible serial bootloader flasher for NanoVNA V2 (GD32F303) & LiteVNA (AT32F403A)."""

from __future__ import annotations

import argparse
import hashlib
import struct
import sys
import time
from pathlib import Path
from typing import Optional

import serial
from serial.tools import list_ports

DEFAULT_VID = 0x04B4
DEFAULT_PID = 0x0008
FALLBACK_PORT = "COM7"

FLASH_BASE_ADDR = 0x08004000
MIN_BIN_SIZE = 20_000
MAX_BIN_SIZE = 245_760  # Up to 240 KiB application ROM region (V2.2 / LiteVNA AT32F403A)
SP_MIN = 0x20000000
SP_MAX = 0x20038000     # GD32F303CC (48 KiB) / AT32F403A (224 KiB SRAM)
RESET_MIN = 0x08004000
RESET_MAX = 0x0803FFFF

CMD_NOP = 0x00
CMD_INDICATE = 0x0D
CMD_READ = 0x10
CMD_WRITE = 0x20
CMD_WRITE4 = 0x22
CMD_WRITEFIFO = 0x28

REG_FLASH_WRITE_START = 0xE0
REG_FLASH_FIFO = 0xE4
REG_DO_REBOOT = 0xEF


def detect_port(explicit_port: Optional[str]) -> str:
    """Return user-specified port or auto-detect NanoVNA V2 (VID 04B4 / PID 0008)."""
    if explicit_port:
        return explicit_port
    for port in list_ports.comports():
        if port.vid == DEFAULT_VID and port.pid == DEFAULT_PID:
            return port.device
    return FALLBACK_PORT


def read_exact(ser: serial.Serial, n: int, timeout: float = 1.5) -> bytes:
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


def validate_firmware_bin(path: Path) -> bytes:
    """Load and validate a NanoVNA V2.2 firmware binary for 0x08004000 bootloader offset."""
    if not path.is_file():
        raise FileNotFoundError(f"Firmware file not found: {path}")
    data = path.read_bytes()
    size = len(data)
    if not (MIN_BIN_SIZE <= size <= MAX_BIN_SIZE):
        raise ValueError(
            f"Invalid firmware size {size} bytes (expected {MIN_BIN_SIZE}..{MAX_BIN_SIZE})."
        )
    initial_sp, reset_vector = struct.unpack_from("<II", data, 0)
    if not (SP_MIN <= initial_sp <= SP_MAX):
        raise ValueError(
            f"Invalid initial SP 0x{initial_sp:08X} (expected 0x{SP_MIN:08X}..0x{SP_MAX:08X})."
        )
    if not (RESET_MIN <= reset_vector <= RESET_MAX):
        raise ValueError(
            f"Invalid reset vector 0x{reset_vector:08X} "
            f"(expected 0x{RESET_MIN:08X}..0x{RESET_MAX:08X} for 0x08004000 bootloader)."
        )
    sha256 = hashlib.sha256(data).hexdigest()
    print(f"Validated binary: {path}")
    print(f"  Size:         {size} bytes")
    print(f"  Initial SP:   0x{initial_sp:08X}")
    print(f"  Reset Vector: 0x{reset_vector:08X}")
    print(f"  SHA256:       {sha256}")
    return data


def detect_bootloader_mode(ser: serial.Serial) -> bool:
    """Return True if device is in Bootload mode (firmwareMajor == 0xFF)."""
    ser.write(bytes([CMD_NOP] * 8))
    ser.flush()
    time.sleep(0.05)
    ser.reset_input_buffer()

    ser.write(b"\x10\xf0\x10\xf1\x10\xf2\x10\xf3\x10\xf4")
    ser.flush()
    resp = read_exact(ser, 5, timeout=1.5)
    if len(resp) != 5:
        print(f"No valid response reading registers (got {len(resp)} bytes: {resp.hex()}).")
        return False

    variant, proto, hw_rev, fw_major, fw_minor = resp
    print(
        f"Registers: variant=0x{variant:02X}, proto=0x{proto:02X}, "
        f"hwRev=0x{hw_rev:02X}, fwMajor=0x{fw_major:02X}, fwMinor=0x{fw_minor:02X}"
    )
    if fw_major == 0xFF:
        print("Bootload mode detected (firmwareMajor == 0xFF).")
        return True

    print(
        f"Device is in NORMAL mode (firmware {fw_major}.{fw_minor}), NOT Bootload mode.\n"
        "To enter Bootload mode: power OFF, hold the leftmost button (JOG LEFT), "
        "and power ON (screen stays solid white)."
    )
    return False


def build_flash_packet(chunk: bytes) -> bytes:
    """Encode a <=1200-byte chunk into WRITEFIFO (0x28 0xE4) blocks followed by INDICATE (0x0D)."""
    parts: list[bytes] = []
    offset = 0
    while offset < len(chunk):
        block = chunk[offset : offset + 255]
        parts.append(bytes([CMD_WRITEFIFO, REG_FLASH_FIFO, len(block)]))
        parts.append(block)
        offset += len(block)
    parts.append(bytes([CMD_INDICATE]))
    return b"".join(parts)


def reboot_device(ser: serial.Serial) -> None:
    """Send bootloader reboot command (0x20 0xEF 0x5E)."""
    ser.write(bytes([CMD_WRITE, REG_DO_REBOOT, 0x5E]))
    ser.flush()


def main() -> int:
    parser = argparse.ArgumentParser(description="Flash NanoVNA V2 over USB serial bootloader")
    parser.add_argument("--port", help="Serial port (default: auto-detect VID 04B4 / PID 0008)")
    parser.add_argument("-f", "--file", type=Path, help="Path to validated .bin firmware file")
    parser.add_argument("--check", action="store_true", help="Only check Bootload mode status")
    parser.add_argument("--reboot", action="store_true", help="Reboot device out of Bootload mode")
    args = parser.parse_args()

    actions = sum([bool(args.file), bool(args.check), bool(args.reboot)])
    if actions != 1:
        parser.error("Specify exactly one of --file/-f, --check, or --reboot.")

    firmware_data: Optional[bytes] = None
    if args.file is not None:
        try:
            firmware_data = validate_firmware_bin(args.file)
        except Exception as exc:
            print(f"ERROR: {exc}", file=sys.stderr)
            return 1

    port_name = detect_port(args.port)
    print(f"Target port: {port_name}")
    try:
        ser = serial.Serial(port_name, baudrate=115200, timeout=0.2)
    except PermissionError as exc:
        print(f"ERROR: Port {port_name} is in use or access denied: {exc}", file=sys.stderr)
        return 2
    except serial.SerialException as exc:
        print(f"ERROR: Failed to open {port_name}: {exc}", file=sys.stderr)
        return 2

    try:
        if not detect_bootloader_mode(ser):
            return 3

        if args.check:
            return 0

        if args.reboot:
            print("Rebooting device...")
            reboot_device(ser)
            return 0

        assert firmware_data is not None
        total = len(firmware_data)
        print(f"Setting flash write start address to 0x{FLASH_BASE_ADDR:08X}...")
        ser.write(bytes([CMD_WRITE4, REG_FLASH_WRITE_START]) + FLASH_BASE_ADDR.to_bytes(4, "little"))
        ser.flush()

        chunk_size = 1200
        written = 0
        while written < total:
            chunk = firmware_data[written : written + chunk_size]
            ser.write(build_flash_packet(chunk))
            ser.flush()
            ack = read_exact(ser, 1, timeout=3.0)
            if len(ack) != 1:
                print(
                    f"\nERROR: Timeout waiting for flash ack at offset {written}/{total}.",
                    file=sys.stderr,
                )
                return 4
            written += len(chunk)
            pct = (written * 100) // total
            print(f"\rFlashing: {written}/{total} bytes ({pct}%)", end="", flush=True)

        print("\nFlashing complete. Rebooting device...")
        reboot_device(ser)
        return 0
    finally:
        ser.close()


if __name__ == "__main__":
    raise SystemExit(main())
