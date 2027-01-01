"""In Ubuntu: starts Artery on an X screen, sends mouse and keys to its window alone and takes pictures of it.
linux/win.ps1 talks to it: a line of JSON there, a line back. It ends with the window, and the window with the talk.
usage: hands.py PORT [PAGE]   or: hands.py site SCRIPT PORT"""
import ctypes as C, json, os, runpy, signal, socket, subprocess, sys, threading, time

X = C.CDLL("libX11.so.6")
P, L, U, I = C.c_void_p, C.c_long, C.c_ulong, C.c_int
KEY_DOWN, KEY_UP, PRESS, RELEASE, MOVE, CLIENT = 2, 3, 4, 5, 6, 33
MASKS = {KEY_DOWN: 1, KEY_UP: 2, PRESS: 4, RELEASE: 8, MOVE: 64, CLIENT: 0}
LEFT, RIGHT, UP, DOWN, CTRL = 1, 3, 4, 5, 4  # buttons, and Ctrl's bit in the state
KEYS = {8: 0xFF08, 9: 0xFF09, 13: 0xFF0D, 27: 0xFF1B, 33: 0xFF55, 34: 0xFF56, 35: 0xFF57, 36: 0xFF50, 37: 0xFF51,
        38: 0xFF52, 39: 0xFF53, 40: 0xFF54, 46: 0xFFFF, 17: 0xFFE3, 0x6B: 0xFFAB, 0x6D: 0xFFAD, 0xBB: 0x2B, 0xBD: 0x2D}
KEYS.update({0x70 + i: 0xFFBE + i for i in range(12)})  # Windows' key numbers, X's key names


class Event(C.Structure):  # XKeyEvent; XButtonEvent and XMotionEvent have the same beginning
    _fields_ = [("type", I), ("serial", U), ("sent", I), ("display", P), ("window", U), ("root", U), ("sub", U), ("time", U),
                ("x", I), ("y", I), ("xr", I), ("yr", I), ("state", C.c_uint), ("detail", C.c_uint), ("same", I), ("room", L * 16)]


class Message(C.Structure):
    _fields_ = [("type", I), ("serial", U), ("sent", I), ("display", P), ("window", U), ("kind", U), ("format", I), ("data", L * 5), ("room", L * 16)]


class Image(C.Structure):
    _fields_ = [("width", I), ("height", I), ("xoffset", I), ("format", I), ("data", P), ("order", I), ("unit", I), ("bit", I),
                ("pad", I), ("depth", I), ("line", I), ("bpp", I)]


for name, answer, takes in [("XOpenDisplay", P, [C.c_char_p]), ("XDefaultRootWindow", U, [P]), ("XInternAtom", U, [P, C.c_char_p, I]),
                            ("XSendEvent", I, [P, U, I, L, P]), ("XKeysymToKeycode", C.c_ubyte, [P, U]), ("XSync", I, [P, I]), ("XFree", I, [P]),
                            ("XkbKeycodeToKeysym", U, [P, C.c_ubyte, I, I]), ("XGetImage", C.POINTER(Image), [P, U, I, I, C.c_uint, C.c_uint, U, I]),
                            ("XDestroyWindow", I, [P, U]), ("XSetErrorHandler", P, [P]),
                            ("XGetGeometry", I, [P, U] + [P] * 7), ("XGetWindowProperty", I, [P, U, U, L, L, I, U] + [P] * 5),
                            ("XQueryTree", I, [P, U] + [P] * 4)]:
    f = getattr(X, name); f.restype, f.argtypes = answer, takes
quiet = C.CFUNCTYPE(I, P, P)(lambda d, e: 0)
X.XSetErrorHandler(C.cast(quiet, P))


class Window:
    def __init__(self, pid):
        self.d = X.XOpenDisplay(None)
        if not self.d: sys.exit("no X screen")
        self.pid, self.w, self.held, self.lock = pid, 0, 0, threading.RLock()
        self.root = X.XDefaultRootWindow(self.d)

    def atom(self, name): return X.XInternAtom(self.d, name.encode(), 0)

    def prop(self, w, name):
        kind, fmt, n, left, data = U(), I(), U(), U(), P()
        X.XGetWindowProperty(self.d, w, self.atom(name), 0, 4096, 0, 0, C.byref(kind), C.byref(fmt), C.byref(n), C.byref(left), C.byref(data))
        if not data.value: return b""
        raw = C.string_at(data.value, n.value * (8 if fmt.value == 32 else fmt.value // 8)); X.XFree(data)
        return raw

    def find(self, w=None, deep=0):
        w = w or self.root
        if self.prop(w, "_NET_WM_PID")[:4] == self.pid.to_bytes(4, "little") and self.prop(w, "_NET_WM_NAME"): return w
        root, up, kids, n = U(), U(), P(), C.c_uint()
        if deep > 3 or not X.XQueryTree(self.d, w, C.byref(root), C.byref(up), C.byref(kids), C.byref(n)) or not kids.value: return 0
        ids = list((U * n.value).from_address(kids.value)); X.XFree(kids)
        return next((f for f in (self.find(k, deep + 1) for k in ids) if f), 0)

    def title(self):
        with self.lock:
            if not self.w: self.w = self.find()
            return self.prop(self.w, "_NET_WM_NAME").decode("utf-8", "replace") if self.w else ""

    def size(self):
        with self.lock:
            root, x, y, w, h, b, d = U(), I(), I(), C.c_uint(), C.c_uint(), C.c_uint(), C.c_uint()
            X.XGetGeometry(self.d, self.w, *(C.byref(v) for v in (root, x, y, w, h, b, d)))
            return w.value, h.value

    def send(self, kind, x=0, y=0, detail=0, state=0):
        e = Event(type=kind, display=self.d, window=self.w, root=self.root, x=int(x), y=int(y), xr=int(x), yr=int(y), state=state,
                  detail=detail, same=1, time=int(time.monotonic() * 1000) & 0x7FFFFFFF)
        with self.lock: X.XSendEvent(self.d, self.w, 0, MASKS[kind], C.byref(e)); X.XSync(self.d, 0)

    def move(self, x, y): self.send(MOVE, x, y, 0, 0x100 if self.held else 0)

    def button(self, x, y, b, down):
        self.send(PRESS if down else RELEASE, x, y, b, 0 if down else 0x80 << b)
        if b == LEFT: self.held = down

    def wheel(self, x, y, d):
        self.move(x, y)
        for _ in range(max(1, abs(d) // 120)): self.button(x, y, UP if d > 0 else DOWN, 1); self.button(x, y, UP if d > 0 else DOWN, 0)

    def key(self, sym, state=0):
        code = X.XKeysymToKeycode(self.d, sym)
        if sym < 0x100 and X.XkbKeycodeToKeysym(self.d, code, 0, 0) != sym: state |= 1  # needs Shift
        self.send(KEY_DOWN, detail=code, state=state); self.send(KEY_UP, detail=code, state=state)

    def close(self):
        m = Message(type=CLIENT, display=self.d, window=self.w, kind=self.atom("WM_PROTOCOLS"), format=32)
        m.data[0] = self.atom("WM_DELETE_WINDOW")
        with self.lock: X.XSendEvent(self.d, self.w, 0, 0, C.byref(m)); X.XSync(self.d, 0)

    def pixels(self, x, y, w, h):
        """Rows of blue, green, red, unused."""
        with self.lock:
            i = X.XGetImage(self.d, self.w, int(x), int(y), w, h, 0xFFFFFFFF, 2)
            if not i: return None
            raw, line = C.string_at(i.contents.data, i.contents.line * h), i.contents.line
            X.XFree(i.contents.data); X.XFree(i)
        return raw if line == w * 4 else b"".join(raw[k * line:k * line + w * 4] for k in range(h))


def family(top):
    """Number, parent, name and MB in RAM of a program and all that it started."""
    all_of, ids = {}, {top}
    for n in filter(str.isdigit, os.listdir("/proc")):
        try: said = dict(line.split(":", 1) for line in open(f"/proc/{n}/status") if ":" in line)
        except OSError: continue
        all_of[int(n)] = int(said["PPid"]), said["Name"].strip(), int(said.get("VmRSS", "0 kB").split()[0]) // 1024
    for _ in range(3): ids |= {n for n, p in all_of.items() if p[0] in ids}
    return ";".join("%d %d %s %d" % (n, *all_of[n]) for n in sorted(ids) if n in all_of)


def answer(w, q):
    """What goes back: a text, or for a picture its size and its points."""
    do, x, y = q["do"], q.get("x", 0), q.get("y", 0)
    if do == "title": return w.title()
    if do == "size": return "%d %d" % w.size()
    if do == "family": return family(w.pid)
    if do == "move": w.move(x, y)
    if do in ("down", "rightdown"): w.button(x, y, LEFT if do == "down" else RIGHT, 1)
    if do in ("up", "rightup"): w.button(x, y, LEFT if do == "up" else RIGHT, 0)
    if do == "wheel": w.wheel(x, y, q["by"])
    if do == "char": w.key(q["key"])
    if do == "key": w.key(KEYS.get(q["key"], q["key"] + 32 if 65 <= q["key"] <= 90 else q["key"]), (CTRL if q.get("ctrl") else 0) | (1 if q.get("shift") else 0))
    if do == "close": w.close()
    if do == "picture":
        wide, high = w.size()
        points = w.pixels(0, 0, wide, high)
        return "#%d %d" % ((wide, high) if points else (0, 0)), points or b""
    return ""


def leave_with(parent):
    """A test that is over ends only wsl.exe; what it started here has to notice that."""
    while os.getppid() == parent: time.sleep(0.3)
    os.killpg(0, signal.SIGKILL)


def site(script, port):
    """A test site of the tests, here instead of on Windows."""
    sys.argv = [script, port]
    runpy.run_path(script, run_name="__main__")


def own_screen():
    """A screen nobody sees, for this window alone: it can't take the focus from whoever uses the PC."""
    ear, mouth = os.pipe()
    subprocess.Popen(["Xvfb", "-displayfd", str(mouth), "-screen", "0", "1920x1200x24", "-nolisten", "tcp", "-terminate"], pass_fds=[mouth], stderr=subprocess.DEVNULL,
                     start_new_session=True)  # it ends with the last window there, which may be one that ours opened
    os.environ["DISPLAY"] = ":" + os.read(ear, 16).decode().strip()


def window(port, page):
    if not os.environ.get("ARTERY_SHOWN"): own_screen()
    door = socket.socket(); door.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); door.bind(("127.0.0.1", port)); door.listen(1)
    env = {k: v for k, v in os.environ.items() if k != "WAYLAND_DISPLAY"} | {"ARTERY_ASIDE": "1"}  # the size that the tests know; only an X window can be sent mouse and keys
    app = subprocess.Popen([os.environ.get("ARTERY_APP") or os.path.expanduser("~/artery/Artery"), *page], env=env)
    threading.Thread(target=lambda: (app.wait(), time.sleep(0.05), os._exit(app.returncode & 0xFF)), daemon=True).start()
    door.settimeout(20)
    talk, _ = door.accept(); talk.settimeout(None); talk.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    w = Window(app.pid)
    for line in talk.makefile("r", encoding="utf-8"):
        got = answer(w, json.loads(line))
        text, points = got if isinstance(got, tuple) else (got, b"")
        talk.sendall(text.replace("\n", " ").encode() + b"\n" + points)
    os.killpg(0, signal.SIGKILL)


if os.getpid() != os.getsid(0): os.setpgid(0, 0)  # a group of its own, to end it all at once
threading.Thread(target=leave_with, args=(os.getppid(),), daemon=True).start()
if sys.argv[1] == "site": site(sys.argv[2], sys.argv[3])
else: window(int(sys.argv[1]), sys.argv[2:])
