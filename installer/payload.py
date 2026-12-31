"""Packs the app for the setup file, in the format that src/payload.cpp reads. Windows itself does the packing
(LZMS, in cabinet.dll)."""
import ctypes
import hashlib
import os
import struct
from concurrent.futures import ThreadPoolExecutor
from ctypes import wintypes

BLOCK = 16 << 20  # every core unpacks blocks of this size on its own
LZMS, BLOCK_SIZE = 5, 1  # COMPRESS_ALGORITHM_LZMS, COMPRESS_INFORMATION_CLASS_BLOCK_SIZE
RT_RCDATA = 10

cabinet = ctypes.WinDLL("cabinet", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
POINTER, SIZE = ctypes.c_void_p, ctypes.c_size_t
cabinet.SetCompressorInformation.argtypes = [POINTER, ctypes.c_int, POINTER, SIZE]
cabinet.Compress.argtypes = [POINTER, POINTER, SIZE, POINTER, SIZE, ctypes.POINTER(SIZE)]
cabinet.CloseCompressor.argtypes = [POINTER]
kernel32.BeginUpdateResourceW.restype = wintypes.HANDLE
kernel32.UpdateResourceW.argtypes = [wintypes.HANDLE, POINTER, wintypes.LPCWSTR, wintypes.WORD, POINTER, wintypes.DWORD]
kernel32.EndUpdateResourceW.argtypes = [wintypes.HANDLE, wintypes.BOOL]


def check(good):
    if not good:
        raise ctypes.WinError(ctypes.get_last_error())


def compress(block):
    handle, size, used = POINTER(), ctypes.c_uint32(BLOCK), SIZE()
    check(cabinet.CreateCompressor(LZMS, None, ctypes.byref(handle)))
    try:
        check(cabinet.SetCompressorInformation(handle, BLOCK_SIZE, ctypes.byref(size), ctypes.sizeof(size)))
        out = ctypes.create_string_buffer(len(block) + (1 << 20))
        check(cabinet.Compress(handle, block, len(block), out, len(out), ctypes.byref(used)))
        return out.raw[:used.value]
    finally:
        cabinet.CloseCompressor(handle)


def cached(block, cache):
    """Packing takes a minute, but most blocks are the same as last time."""
    file = cache / hashlib.sha256(block).hexdigest()
    if not file.exists():
        new = file.with_suffix(".new")
        new.write_bytes(compress(block))
        new.replace(file)
    os.utime(file)
    return file.read_bytes()


def forget_old(cache, keep=100):
    for file in sorted(cache.iterdir(), key=lambda f: -f.stat().st_mtime)[keep:]:
        file.unlink()


def make_payload(files, changing, cache):
    """files: path by name. changing: names of those that every build changes; they get blocks of their own."""
    cache.mkdir(parents=True, exist_ok=True)
    listing = "".join(name + "\n" for name in sorted(files)).encode()
    names = sorted(files, key=lambda n: (n in changing, files[n].suffix, -files[n].stat().st_size, n))
    contents = {name: files[name].read_bytes() for name in names} | {"uninstall.txt": listing}
    parts = [b"".join(c for n, c in contents.items() if (n in changing or n not in files) == last) for last in (False, True)]
    blocks = [part[i:i + BLOCK] for part in parts for i in range(0, len(part), BLOCK)]
    with ThreadPoolExecutor() as pool:
        packed = list(pool.map(lambda b: cached(b, cache), blocks))
    forget_old(cache)
    head = b"BLDSHD01" + struct.pack("<II", len(contents), len(blocks))
    head += b"".join(struct.pack("<QI", len(c), len(n.encode())) + n.encode() for n, c in contents.items())
    head += b"".join(struct.pack("<II", len(p), len(b)) + hashlib.sha256(b).digest() for b, p in zip(blocks, packed))
    return head + b"".join(packed)


def add_payload(program, payload):
    handle = kernel32.BeginUpdateResourceW(str(program), False)
    check(handle)
    check(kernel32.UpdateResourceW(handle, RT_RCDATA, "PAYLOAD", 0, payload, len(payload)))
    check(kernel32.EndUpdateResourceW(handle, False))
