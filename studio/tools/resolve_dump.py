"""Resolve a Windows x64 minidump exception site using the matching private archive."""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile


def resolve(dump, archive, addr2line, frame_rva=None):
    exe = archive / "MoleculeStudio.exe"
    symbols = archive / "MoleculeStudio.debug"
    pe = exe.read_bytes()
    if hashlib.sha256(pe).hexdigest() != archive.name:
        raise ValueError("Archive executable hash mismatch")
    nt = struct.unpack_from("<I", pe, 60)[0]
    timestamp = struct.unpack_from("<I", pe, nt + 8)[0]
    preferred = struct.unpack_from("<Q", pe, nt + 48)[0]
    size = struct.unpack_from("<I", pe, nt + 80)[0]
    with dump.open("rb") as f:
        def read(offset, length):
            f.seek(offset)
            data = f.read(length)
            if len(data) != length:
                raise ValueError("Incomplete minidump")
            return data
        sig, _, count, directory = struct.unpack("<4sIII", read(0, 16))
        if sig != b"MDMP":
            raise ValueError("Expected a Windows minidump")
        streams = {}
        for i in range(count):
            kind, _, offset = struct.unpack("<III", read(directory + 12*i, 12))
            streams[kind] = offset
        address = None if frame_rva is not None else struct.unpack("<Q", read(streams[6] + 24, 8))[0]
        modules = streams[4]
        for i in range(struct.unpack("<I", read(modules, 4))[0]):
            base, length, _, stamp, name = struct.unpack("<QIIII", read(modules + 4 + i*108, 24))
            path = read(name+4, struct.unpack("<I",read(name,4))[0]).decode("utf-16le")
            if frame_rva is not None and Path(path).name.lower() == exe.name.lower():
                if not 0 <= frame_rva < length:
                    raise ValueError("Frame RVA outside executable")
                address = base + frame_rva
            if address is not None and base <= address < base + length:
                if Path(path).name.lower() != exe.name.lower() or (size,timestamp) != (length,stamp):
                    raise ValueError("Fault module does not match archived executable: "+path)
                result = subprocess.check_output([addr2line,"-C","-f","-i","-e",str(symbols),
                                                  hex(preferred+address-base)],text=True)
                if "??" in result:
                    raise ValueError("No source location for this instruction")
                return result
        raise ValueError("Exception site outside listed modules")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive",type=Path)
    p.add_argument("dump",type=Path,nargs="?")
    p.add_argument("--addr2line",default="addr2line")
    p.add_argument("--frame-rva",type=lambda s:int(s,0),help="MoleculeStudio.exe frame offset from debugger stack, e.g. 0x12345")
    p.add_argument("--self-test",action="store_true")
    args = p.parse_args()
    if args.self_test:
        with tempfile.TemporaryDirectory() as temp:
            dump = Path(temp)/"test.dmp"
            subprocess.run([args.archive/"MoleculeStudio.exe","--symbol-test-dump",dump],check=True,timeout=60)
            location = resolve(dump,args.archive,args.addr2line)
            if "writeSymbolTestDump" not in location or "symbol_test.hpp:" not in location:
                raise RuntimeError(location)
            (args.archive/"symbol-test.txt").write_text(location,encoding="utf-8")
            print(location)
    elif args.dump:
        print(resolve(args.dump,args.archive,args.addr2line,args.frame_rva))
    else:
        p.error("supply a dump or --self-test")
