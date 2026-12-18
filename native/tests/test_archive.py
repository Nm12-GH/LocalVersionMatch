"""Run after compiling native/tests/archive.c into .venv/archive.exe."""
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile

def archive():
    meta = b"metadata"
    cid = hashlib.sha256(meta).hexdigest()[:32].encode()
    names = cid + b".cnmt.nca\0" + b"0"*32 + b".nca\0"
    return (struct.pack("<4sIII", b"PFS0", 2, len(names), 0)
            + struct.pack("<QQII", 0, len(meta), 0, 0)
            + struct.pack("<QQII", len(meta), 3, 42, 0)
            + names + meta + b"end")

with tempfile.TemporaryDirectory() as tmp:
    source = Path(tmp) / "test.nsp"
    def scan(data):
        source.write_bytes(data)
        return subprocess.run([".venv/archive.exe", source], timeout=5).returncode
    good = archive()
    assert scan(good) == 0  # no XML
    for data in (good[:-1], good[:4], good[:4]+b"\xff"*4+good[8:],
                 good[:32]+b"\xff"*4+good[36:], good[:40]+bytes(8)+good[48:],
                 good.replace(b"metadata", b"bad-meta"), good.replace(b".nca\0", b".ncaX")):
        assert scan(data) == 1
    print("PASS: no XML, truncated file, directory limits, name, overlap and metadata checks")
