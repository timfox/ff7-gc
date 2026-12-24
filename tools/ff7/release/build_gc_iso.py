#!/usr/bin/env python3
"""Build a small bootable GameCube disc: DOL + flat FST of files (release-v001 copy of build_gc_iso.py).

--id sets the 6-char disc ID (default FF7G01; FF7T01 + autoboot.cfg = the test runner's autoboot), --name the
disc name shown by loaders such as Swiss (max 63 chars, no emulator branding). No ISO9660.
Usage: build_gc_iso.py --dol X.dol --out X.iso [--file name=path ...] [--text name=content ...]
Reuses the minimal apploader (gamecube-apploader.c/.ld) from the HL1 port tooling.
"""
import argparse, os, struct, subprocess, shutil, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
HDR = 0x3000
APP_ADDR = 0x81200000
APP_HDR = 0x2440
APP_DATA = APP_HDR + 0x20

def align(v, a): return (v + a - 1) & ~(a - 1)

def tool(n):
    p = Path(os.environ.get("DEVKITPRO", "/home/tim/gc-port/ff7/work/deps/dkp")) / "devkitPPC/bin" / f"powerpc-eabi-{n}"
    return str(p) if p.is_file() else shutil.which(f"powerpc-eabi-{n}")

def parse_dol(b):
    secs = []
    for cnt, o, a, s in ((7, 0x00, 0x48, 0x90), (11, 0x1C, 0x64, 0xAC)):
        for i in range(cnt):
            off, addr, size = (struct.unpack_from(">I", b, base + i*4)[0] for base in (o, a, s))
            if size: secs.append((off, addr, size))
    bss, bsz, entry = struct.unpack_from(">III", b, 0xD8)
    return secs, bss, bsz, entry

def apploader(dol_bytes, dol_off, fst_off, fst_size):
    secs, bss, bsz, entry = parse_dol(dol_bytes)
    secs = [(dol_off + o, a, s) for o, a, s in secs] + [(fst_off, 0x81700000, fst_size)]
    with tempfile.TemporaryDirectory(prefix="ff7iso-") as t:
        t = Path(t)
        (t / "gamecube-apploader-sections.h").write_text(
            f"#define APPLOADER_SECTION_COUNT {len(secs)}\n#define APPLOADER_BSS_ADDRESS 0x{bss:08x}u\n"
            f"#define APPLOADER_BSS_SIZE 0x{bsz:08x}u\n#define APPLOADER_ENTRY_POINT 0x{entry:08x}u\n"
            f"#define APPLOADER_FST_ADDRESS 0x81700000u\n#define APPLOADER_FST_SIZE 0x{fst_size:08x}u\n"
            "static const apploader_section_t apploader_sections[] =\n{\n" +
            ",\n".join(f"\t{{ 0x{o:08x}u, 0x{a:08x}u, 0x{s:08x}u }}" for o, a, s in secs) + "\n};\n")
        gcc = tool("gcc")
        subprocess.run([gcc, "-c", str(HERE/"gamecube-apploader.c"), "-o", str(t/"a.o"), "-Os", "-mcpu=750", "-m32",
                        "-mhard-float", "-ffreestanding", "-fno-pic", "-ffunction-sections", "-fdata-sections",
                        "-msdata=none", "-I", str(t)], check=True)
        subprocess.run([gcc, str(t/"a.o"), "-o", str(t/"a.elf"), "-nostdlib", "-nodefaultlibs",
                        f"-Wl,-T,{HERE/'gamecube-apploader.ld'}", "-Wl,--gc-sections"], check=True)
        subprocess.run([tool("objcopy"), "-O", "binary", str(t/"a.elf"), str(t/"a.bin")], check=True)
        r = (t / "a.bin").read_bytes()
    assert len(r) <= HDR - APP_DATA, "apploader too large"
    return r

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dol", required=True); ap.add_argument("--id", default="FF7G01"); ap.add_argument("--name", default="FF7 N64 GameCube disc"); ap.add_argument("--out", required=True)
    ap.add_argument("--file", action="append", default=[]); ap.add_argument("--text", action="append", default=[])
    a = ap.parse_args()
    dol = Path(a.dol).read_bytes()
    if dol[:4] == b"\x7fELF": raise SystemExit("need an elf2dol DOL, not an ELF")
    files = []  # (name, path|None, bytes|None, size)
    for f in a.file:
        n, p = f.split("=", 1); files.append((n, Path(p), None, Path(p).stat().st_size))
    for f in a.text:
        n, c = f.split("=", 1); c = c.encode().decode("unicode_escape").encode(); files.append((n, None, c, len(c)))
    dol_off = align(HDR, 0x800)
    names = bytearray(); ents = []
    for n, p, c, sz in files:
        ents.append(len(names)); names += n.encode() + b"\0"
    fst_size = 12 * (len(files) + 1) + len(names)
    fst_off = align(dol_off + len(dol), 0x800)
    cur = align(fst_off + fst_size, 0x8000)
    offs = []
    for n, p, c, sz in files:
        offs.append(cur); cur = align(cur + sz, 0x8000)
    fst = bytearray(struct.pack(">III", 0x01000000, 0, len(files) + 1))
    for i, (n, p, c, sz) in enumerate(files):
        fst += struct.pack(">III", ents[i], offs[i], sz)
    fst += names
    hdr = bytearray(HDR)
    assert len(a.id)==6; hdr[0:6] = a.id.encode(); nm = a.name.encode()[:63]; hdr[0x20:0x20+len(nm)] = nm
    struct.pack_into(">I", hdr, 0x1C, 0xC2339F3D)
    for o, v in ((0x420, dol_off), (0x424, fst_off), (0x428, fst_size), (0x42C, fst_size)):
        struct.pack_into(">I", hdr, o, v)
    struct.pack_into(">I", hdr, 0x458, 1)
    ap_bin = apploader(dol, dol_off, fst_off, fst_size)
    struct.pack_into(">I", hdr, 0x2450, APP_ADDR); struct.pack_into(">I", hdr, 0x2454, len(ap_bin))
    hdr[APP_DATA:APP_DATA+len(ap_bin)] = ap_bin
    with open(a.out, "wb") as o:
        o.write(hdr); o.seek(dol_off); o.write(dol); o.seek(fst_off); o.write(fst)
        for (n, p, c, sz), off in zip(files, offs):
            o.seek(off)
            if p: 
                with open(p, "rb") as s: shutil.copyfileobj(s, o)
            else: o.write(c)
        o.truncate(cur)
    print(f"built {a.out} ({cur} bytes, {len(files)} files)")
main()
