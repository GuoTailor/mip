import ctypes, ctypes.util, sys, time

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
cg.CGEventSetIntegerValueField.argtypes = [ctypes.c_void_p, ctypes.c_uint32, ctypes.c_int64]
cf.CFRelease.argtypes = [ctypes.c_void_p]
cg.CGDisplayPixelsWide.restype = ctypes.c_size_t
cg.CGDisplayPixelsWide.argtypes = [ctypes.c_uint32]
cg.CGDisplayPixelsHigh.restype = ctypes.c_size_t
cg.CGDisplayPixelsHigh.argtypes = [ctypes.c_uint32]

def click(x, y):
    for typ in (1, 2):
        ev = cg.CGEventCreateMouseEvent(None, typ, CGPoint(x, y), 0)
        cg.CGEventPost(0, ev)
        cf.CFRelease(ev)
        time.sleep(0.08)

def key(code, down):
    ev = cg.CGEventCreateKeyboardEvent(None, code, down)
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

def main():
    pw = sys.stdin.readline().rstrip("\r\n")
    w, h = cg.CGDisplayPixelsWide(0), cg.CGDisplayPixelsHigh(0)
    print("display", w, h, flush=True)
    # click password button around 0.497,0.91 of screen
    click(w * 0.497, h * 0.912)
    time.sleep(0.8)
    type_text(pw)
    time.sleep(0.3)
    key(36, True)
    time.sleep(0.08)
    key(36, False)
    time.sleep(2.0)

main()
