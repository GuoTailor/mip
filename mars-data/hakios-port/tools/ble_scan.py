import asyncio, sys, time
from bleak import BleakScanner

async def main(duration):
    seen = {}
    end = time.time() + duration

    def cb(device, adv):
        key = device.address
        mf = adv.manufacturer_data or {}
        apple = mf.get(0x004c)
        name = device.name or adv.local_name or ""
        interesting = apple is not None or "iphone" in name.lower() or bool(name)
        if interesting:
            sig = (tuple(sorted(mf.keys())), bytes(apple) if apple else b"", name)
            if seen.get(key) != sig:
                seen[key] = sig
                now = time.strftime("%H:%M:%S")
                print(now, key, name, "rssi", adv.rssi, "apple", apple.hex() if apple else None, "mfkeys", list(mf.keys()), flush=True)

    scanner = BleakScanner(detection_callback=cb)
    await scanner.start()
    try:
        await asyncio.sleep(max(1, duration))
    finally:
        await scanner.stop()

asyncio.run(main(float(sys.argv[1]) if len(sys.argv) > 1 else 60))
