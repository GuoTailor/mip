import ctypes, sys, time

cg = ctypes.CDLL("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics")
cf = ctypes.CDLL("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation")

class CGPoint(ctypes.Structure):
    _fields_ = [("x", ctypes.c_double), ("y", ctypes.c_double)]

cg.CGEventCreateMouseEvent.restype = ctypes.c_void_p
cg.CGEventCreateMouseEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint32, CGPoint, ctypes.c_uint32]
cg.CGEventCreateKeyboardEvent.restype = ctypes.c_void_p
cg.CGEventCreateKeyboardEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint16, ctypes.c_bool]
cg.CGEventKeyboardSetUnicodeString.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_void_p]
cg.CGEventPost.argtypes = [ctypes.c_uint32, ctypes.c_void_p]
cg.CGEventSetFlags.argtypes = [ctypes.c_void_p, ctypes.c_uint64]
cf.CFRelease.argtypes = [ctypes.c_void_p]

def mouse(typ, x, y, button=0):
    ev = cg.CGEventCreateMouseEvent(None, typ, CGPoint(x, y), button)
    cg.CGEventPost(0, ev)
    cf.CFRelease(ev)

def click(x, y, count=1):
    for _ in range(count):
        mouse(5, x, y)
        time.sleep(0.05)
        mouse(1, x, y)
        time.sleep(0.08)
        mouse(2, x, y)
        time.sleep(0.12)

def key(code, down=True, flags=0):
    ev = cg.CGEventCreateKeyboardEvent(None, code, down)
    if flags:
        cg.CGEventSetFlags(ev, flags)
    cg.CGEventPost(0, ev)
    cf.CFRelease(ev)

def type_text(s):
    for ch in s:
        buf = ctypes.create_string_buffer(ch.encode("utf-16-le"))
        ev = cg.CGEventCreateKeyboardEvent(None, 0, True)
        cg.CGEventKeyboardSetUnicodeString(ev, 1, ctypes.cast(buf, ctypes.c_void_p))
        cg.CGEventPost(0, ev)
        cf.CFRelease(ev)
        time.sleep(0.03)
        ev = cg.CGEventCreateKeyboardEvent(None, 0, False)
        cg.CGEventPost(0, ev)
        cf.CFRelease(ev)
        time.sleep(0.05)

def drag(x0, y0, x1, y1, steps=20, dur=0.5):
    mouse(5, x0, y0)
    time.sleep(0.1)
    mouse(1, x0, y0)
    time.sleep(0.1)
    for i in range(1, steps + 1):
        x = x0 + (x1 - x0) * i / steps
        y = y0 + (y1 - y0) * i / steps
        mouse(6, x, y)
        time.sleep(dur / steps)
    mouse(2, x1, y1)

args = sys.argv[1:]
if not args:
    sys.exit(1)
op = args[0]
if op == "click":
    click(float(args[1]), float(args[2]), int(args[3]) if len(args) > 3 else 1)
elif op == "move":
    mouse(5, float(args[1]), float(args[2]))
elif op == "key":
    code = int(args[1])
    flags = int(args[2]) if len(args) > 2 else 0
    key(code, True, flags)
    time.sleep(0.06)
    key(code, False, flags)
elif op == "type":
    type_text(args[1])
elif op == "drag":
    drag(float(args[1]), float(args[2]), float(args[3]), float(args[4]))
elif op == "sleep":
    time.sleep(float(args[1]))
else:
    sys.exit(2)
