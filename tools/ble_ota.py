#!/usr/bin/env python3
"""Upload a program to a VITAS32 board over Bluetooth (BLE OTA).

    pip install bleak
    python ble_ota.py MySketch.ino.bin                 # first VITAS32 board found
    python ble_ota.py MySketch.ino.bin -n VITAS32-01   # board with this name
    python ble_ota.py MySketch.ino.bin -p 1234         # board that has a password
    python ble_ota.py --scan                           # list boards nearby

The sketch on the board must call ble_ota("name") (see src/vitas_ota.h).
"""
import argparse
import asyncio
import struct
import sys
import time

from bleak import BleakClient, BleakScanner

SERVICE = "c5a0f000-1d3b-4b6e-9a3e-5f2d0b7a1c00"
CONTROL = "c5a0f001-1d3b-4b6e-9a3e-5f2d0b7a1c00"
DATA = "c5a0f002-1d3b-4b6e-9a3e-5f2d0b7a1c00"
INFO = "c5a0f003-1d3b-4b6e-9a3e-5f2d0b7a1c00"
CHUNK = 512
READY, DONE = 0x10, 0x12
ERRORS = {0xE1: "wrong password", 0xE2: "cannot begin", 0xE3: "write failed",
          0xE4: "verify failed", 0xE5: "not started", 0xE6: "size mismatch"}


async def scan(timeout=5.0):
    found = await BleakScanner.discover(timeout=timeout, return_adv=True)
    return [(d, adv) for d, adv in found.values()
            if SERVICE in [u.lower() for u in adv.service_uuids]]


async def upload(path, name=None, password="", force=False):
    data = open(path, "rb").read()
    if not data or data[0] != 0xE9:
        sys.exit(f"{path} is not an ESP32 program (.ino.bin)")
    if SERVICE.encode() not in data and not force:
        sys.exit("The new program has no Bluetooth upload in it, so the next upload would need USB.\n"
                 "Turn on Tools > Bluetooth Upload: Enabled (NHK Board) or call ble_ota(). --force to upload anyway.")

    print("Searching...")
    boards = await scan()
    if name:
        boards = [b for b in boards if (b[1].local_name or b[0].name) == name]
    if not boards:
        sys.exit("No VITAS32 board found (is it on, and does its sketch call ble_ota()?)")
    dev = boards[0][0]
    print(f"Connecting to {dev.name} ({dev.address})...")

    status = asyncio.Queue()
    failure = []

    def on_notify(_, msg: bytearray):
        st = msg[0]
        val = struct.unpack_from("<I", msg, 1)[0] if len(msg) >= 5 else 0
        text = bytes(msg[5:]).decode(errors="replace")
        if st >= 0xE0:
            failure.append((st, text))
        status.put_nowait((st, val, text))

    def describe(st, text):
        return f"{ERRORS.get(st, hex(st))}" + (f": {text}" if text else "")

    async with BleakClient(dev) as client:
        info = (await client.read_gatt_char(INFO)).decode().split("|")
        print(f"Board: {info[1]}, current program built {info[2]}, room for {int(info[3]) // 1024} KB")
        if len(data) > int(info[3]):
            sys.exit("The program is too big: pick a partition scheme with a bigger OTA app slot")
        await client.start_notify(CONTROL, on_notify)

        pw = password.encode()
        await client.write_gatt_char(CONTROL, bytes([0x01]) + struct.pack("<I", len(data)) + pw, response=True)
        st, _, text = await asyncio.wait_for(status.get(), 10)
        if st != READY:
            sys.exit(describe(st, text))

        t0 = time.time()
        for off in range(0, len(data), CHUNK):
            if failure:
                sys.exit(describe(*failure[0]))
            await client.write_gatt_char(DATA, data[off:off + CHUNK], response=True)
            done = min(off + CHUNK, len(data))
            kbs = done / 1024 / max(time.time() - t0, 1e-3)
            print(f"\r{done * 100 // len(data):3d}%  {done // 1024}/{len(data) // 1024} KB  {kbs:.1f} KB/s",
                  end="", flush=True)
        print()
        if failure:
            sys.exit(describe(*failure[0]))

        print("Checking...")
        await client.write_gatt_char(CONTROL, bytes([0x02]), response=True)
        while True:
            st, _, text = await asyncio.wait_for(status.get(), 20)
            if st == DONE:
                print(f"Done in {time.time() - t0:.0f} s, the board is restarting into the new program")
                return
            if st >= 0xE0:
                sys.exit(describe(st, text))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("bin", nargs="?", help="the .ino.bin file")
    ap.add_argument("-n", "--name", help="Bluetooth name of the board")
    ap.add_argument("-p", "--password", default="", help="password, if the board has one")
    ap.add_argument("--scan", action="store_true", help="list VITAS32 boards nearby")
    ap.add_argument("--force", action="store_true", help="upload even if the program has no Bluetooth upload")
    a = ap.parse_args()
    if a.scan:
        for d, adv in asyncio.run(scan()):
            print(f"{adv.local_name or d.name}\t{d.address}\t{adv.rssi} dBm")
        return
    if not a.bin:
        ap.error("give the .bin file (or --scan)")
    asyncio.run(upload(a.bin, a.name, a.password, a.force))


if __name__ == "__main__":
    main()
