"""Build a compact, offset-only Switch sender index."""
import argparse
import hashlib
from pathlib import Path
import struct

from local_version_match import (load_keyfile, load_update_nsp, extract_delivery_hmac_keys,
                                 build_application_delivery_info, build_system_delivery_info)


def index_package(pkg, info, system):
    if pkg.content_meta_type != 0x81 or pkg.patch_title_id != pkg.application_id + 0x800:
        raise ValueError("Expected a Switch patch")
    if not 1 <= len(pkg.contents) <= 4096 or len(pkg.tickets) > 32:
        raise ValueError("Unsupported entry count")
    records = bytearray()
    with pkg.nsp_path.open("rb") as f:
        _, count, strings, _ = struct.unpack("<4sIII", f.read(16))
        entries = [struct.unpack("<QQII", f.read(24)) for _ in range(count)]
        names = f.read(strings)
        base = f.tell()
        size = f.seek(0, 2)
        parts = {}
        for offset, length, pos, _ in entries:
            name = names[pos:names.index(b"\0", pos)]
            if not length or base + offset + length > size:
                raise ValueError("Invalid PFS0 entry")
            if name.endswith((b".tik", b".cert")):
                if length > 65536:
                    raise ValueError("Oversized ticket or certificate")
                f.seek(base + offset)
                parts[f.read(length)] = base + offset
        for cid, ent in pkg.contents.items():
            records += struct.pack("<16sQQ", cid, ent.offset, ent.size)
        for rid, (ticket, cert) in pkg.tickets.items():
            records += struct.pack("<16sQQII", rid, parts[ticket], parts[cert], len(ticket), len(cert))
        f.seek(0)
        digest = hashlib.file_digest(f, "sha256").digest()
    return struct.pack("<4sIIQ32sIQ16s16s56s256s", b"LVM4", len(pkg.contents),
                       len(pkg.tickets), size, digest, pkg.nacp_3028, pkg.total_delivery_size,
                       pkg.display_version.encode(), pkg.meta_key, pkg.meta_packaged_info, info) + system + records


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("nsp", type=Path)
    ap.add_argument("--keys", type=Path, default=Path("switch/prod.keys"))
    ap.add_argument("--firmware", type=Path, default=Path("switch"))
    args = ap.parse_args()
    keys = load_keyfile(args.keys)
    pkg = load_update_nsp(args.nsp, keys)
    system_key, app_key = extract_delivery_hmac_keys(args.firmware, keys)
    data = index_package(pkg, build_application_delivery_info(app_key, pkg),
                         build_system_delivery_info(system_key))
    out = Path(str(pkg.nsp_path) + ".lvm4")
    out.write_bytes(data)
    print(f"{pkg.application_id:016X} v{pkg.version} -> {out}")


if __name__ == "__main__":
    main()
