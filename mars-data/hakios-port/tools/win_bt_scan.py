import asyncio, sys, time
from winrt.windows.devices.bluetooth import BluetoothDevice, BluetoothLEDevice
from winrt.windows.devices.enumeration import DeviceInformation, DeviceInformationKind

seen = {}

def show(kind, dev):
    try:
        name = dev.name or ""
        addr = 0
        try:
            addr = dev.properties.get("System.Devices.Aep.DeviceAddress", 0) or 0
        except Exception:
            pass
        if isinstance(addr, str):
            addr = int(addr.replace(":", ""), 16) if addr else 0
        is_paired = False
        try:
            is_paired = bool(dev.pairing.is_paired)
        except Exception:
            try:
                is_paired = bool(dev.properties.get("System.Devices.Aep.IsPaired", False))
            except Exception:
                pass
        rssi = None
        try:
            rssi = dev.properties.get("System.Devices.Aep.SignalStrength")
        except Exception:
            pass
        key = (kind, dev.id)
        sig = (name, addr, is_paired, rssi)
        if seen.get(key) != sig:
            seen[key] = sig
            now = time.strftime("%H:%M:%S")
            print(now, kind, f"{addr:012X}" if addr else "-", name, "paired", is_paired, "rssi", rssi, "id", dev.id[:90], flush=True)
    except Exception as e:
        print("err", kind, repr(e), flush=True)

def handler(kind):
    def h(*args):
        dev = next((x for x in args if hasattr(x, "id") and hasattr(x, "name")), None)
        if dev is not None:
            show(kind, dev)
    return h

async def main(duration):
    watchers = []
    for kind, selector in (
        ("classic", BluetoothDevice.get_device_selector()),
        ("le", BluetoothLEDevice.get_device_selector()),
    ):
        w = DeviceInformation.create_watcher(selector, [])
        h = handler(kind)
        w.add_added(h)
        w.add_updated(h)
        w.start()
        watchers.append(w)
    try:
        await asyncio.sleep(max(1, duration))
    finally:
        for w in watchers:
            try:
                w.stop()
            except Exception:
                pass

asyncio.run(main(float(sys.argv[1]) if len(sys.argv) > 1 else 30))
