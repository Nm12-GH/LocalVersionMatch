"""Run from the project root after building native/tests/host.c."""
import hashlib
from local_version_match.delivery import build_system_delivery_info
import socket
import struct
import subprocess
import tempfile
from pathlib import Path
from prepare import index_package, build_application_delivery_info
from local_version_match.nsp import UpdatePackage, NspFileEntry


def exact(s, n):
    buf = bytearray()
    while len(buf) < n:
        chunk = s.recv(n-len(buf))
        assert chunk
        buf.extend(chunk)
    return buf


def frame(s, kind):
    flag, msg, size = struct.unpack(">BB2xI", exact(s, 8))
    assert flag == 16 and msg == kind
    return exact(s, size)


def send(s, kind, body=b""):
    s.sendall(struct.pack(">BB2xI", 16, kind, len(body)) + body)


def request(s, kind, arg, expected):
    s.sendall(struct.pack("<4sB3xQ", b"LDRq", kind, len(arg)) + arg)
    assert exact(s, 16) == struct.pack("<4sB3xQ", b"LDRs", kind, len(expected))
    assert exact(s, len(expected)) == expected


def test(root, disconnect=False):
    nsp, idx = root/"sample.nsp", root/"sample.nsp.lvm4"
    blob = bytes(range(256))*2500
    sha = hashlib.sha256(blob).digest()
    cid = sha[:16]
    ticket, cert, rid = b"T"*700, b"C"*128, bytes(range(16))
    names = b"a.nca\0a.tik\0a.cert\0"
    head = struct.pack("<4sIII", b"PFS0", 3, len(names), 0)
    payload = b""
    for pos, data in [(0, blob), (6, ticket), (12, cert)]:
        head += struct.pack("<QQII", len(payload), len(data), pos, 0)
        payload += data
    nsp.write_bytes(head+names+payload)
    key = struct.pack("<QIB3x", 0x1800, 7, 0x81)
    meta = sha + cid + struct.pack("<Q", len(blob))
    ent = NspFileEntry("a.nca", len(head+names), len(blob))
    pkg = UpdatePackage(nsp, 0x1000, 0x1800, 7, 0x81, 1, "1.2", 0, len(blob),
                        key, meta, {cid: ent}, {rid: (ticket, cert)})
    info = build_application_delivery_info(bytes(32), pkg)
    raw = index_package(pkg, info, build_system_delivery_info(bytes(32)))
    assert raw[20:52] == hashlib.sha256(nsp.read_bytes()).digest()
    cmd = [".venv/host.exe", idx, nsp]
    for bad in (raw[:-1], raw+b"!", raw[:680]+bytes([255])*8+raw[688:], raw[:432]+bytes(2)+raw[434:]):
        idx.write_bytes(bad)
        assert subprocess.run(cmd, timeout=5).returncode == 2
    idx.write_bytes(raw)
    original = nsp.read_bytes()
    for bad in (original[:-1], b"BAD!" + original[4:]):
        nsp.write_bytes(bad)
        assert subprocess.run(cmd, timeout=5).returncode == 2
    # A different full-file digest must not block opening a same-size archive.
    nsp.write_bytes(original)
    idx.write_bytes(raw[:20] + bytes(32) + raw[52:])
    with socket.socket() as listener:
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.settimeout(6)
        listener.bind(("127.0.0.1", 55555))
        listener.listen()
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True)
        try:
            ctrl, _ = listener.accept()
            with ctrl:
                ctrl.settimeout(5)
                join = frame(ctrl, 5)
                assert len(join)==784 and join[528:]==info and join[400:408]==info[8:16]
                send(ctrl, 7)
                send(ctrl, 9, bytes(680))
                send(ctrl, 9, bytes(680))
                ctrl.sendall(struct.pack(">BB2xI", 16 if disconnect else 17, 10, 0))
                assert frame(ctrl, 24)==join
                send(ctrl, 9, bytes(680))
                send(ctrl, 11, bytes(1408))
                if disconnect:
                    ctrl.shutdown(socket.SHUT_WR)
                    output, _ = proc.communicate(timeout=5)
                    assert proc.returncode == 4 and "LCS RX 0B" in output and "peer closed" in output, output
                    return
                assert join[136:392] == build_system_delivery_info(bytes(32)), "missing upstream system profile"
                send(ctrl, 12)
                assert frame(ctrl, 13)==bytes([2])+bytes(259)
                send(ctrl, 18)
                assert frame(ctrl, 19)==bytes([2])+bytes(7)
                send(ctrl, 20, bytes([1])+bytes(23))
                assert frame(ctrl, 21)==bytes([2,1])+bytes(6)+key
                with socket.create_connection(("127.0.0.1", 55556), timeout=5) as s:
                    request(s, 1, key, meta)
                    request(s, 4, bytes(8), b"")
                    request(s, 2, cid+bytes(8), blob)
                    request(s, 3, rid, struct.pack("<II",700,128)+ticket+cert)
                    s.sendall(b"LDRq"+bytes(12))
                join[2]=1
                assert frame(ctrl, 24)==join
                send(ctrl, 28)
            assert proc.wait(timeout=5)==0
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()


if __name__=="__main__":
    with tempfile.TemporaryDirectory() as temp:
        test(Path(temp), disconnect=True)
        test(Path(temp))
    print("PASS: disconnect, alternate flags, malformed indexes, LCS, NIM, streamed bytes and ticket offsets")
