#!/usr/bin/env python3
"""Static look-ups in the game executables, without a disassembler database.

  pescan.py pat  "55 8B EC ? ?"            every match of a byte pattern in .text
  pescan.py rtti UGameEngine               the class's vtables and their entries
  pescan.py vt   0x2a1b2c3 [count]         entries of a vtable
  pescan.py xref 0x3105000                 absolute references to an address
  pescan.py str  "FovAngle"                strings containing the text, with references
  pescan.py dis  0x401000 [bytes]          disassembly from an address (llvm-objdump)
  pescan.py fn   0x401234                  the function an address lies in (heuristic)
  pescan.py call 0x5acb60                  every direct call or jump to an address

--exe dx11|dx9|PATH picks the binary (default dx11).
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "pe"))
from peimg import PEImage  # noqa: E402

GAME_DIRS = [
    os.path.expanduser("~/.local/share/Steam/steamapps/common/Tom Clancy's Splinter Cell Blacklist/src/SYSTEM"),
    "/run/media/nadi/Games/SteamLibrary/steamapps/common/Tom Clancy's Splinter Cell Blacklist/src/SYSTEM",
]
EXE_NAMES = {"dx11": "Blacklist_DX11_game.exe", "dx9": "Blacklist_game.exe"}


def resolve_exe(choice: str) -> str:
    if choice in EXE_NAMES:
        for folder in GAME_DIRS:
            path = os.path.join(folder, EXE_NAMES[choice])
            if os.path.exists(path):
                return path
        raise SystemExit(f"{EXE_NAMES[choice]} not found in {GAME_DIRS}")
    return choice


def disassemble(path: str, va: int, size: int) -> str:
    result = subprocess.run(
        ["llvm-objdump", "-d", "--x86-asm-syntax=intel", "--no-show-raw-insn",
         f"--start-address={va:#x}", f"--stop-address={va + size:#x}", path],
        capture_output=True, text=True, check=True)
    lines = [line for line in result.stdout.splitlines() if line.startswith(" ") or line.startswith("0")]
    return "\n".join(line for line in lines if ":" in line)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", default="dx11")
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("pat"); p.add_argument("pattern"); p.add_argument("--section", default=".text")
    p = sub.add_parser("rtti"); p.add_argument("name"); p.add_argument("--entries", type=int, default=0)
    p = sub.add_parser("vt"); p.add_argument("address"); p.add_argument("count", nargs="?", type=int, default=400)
    p = sub.add_parser("xref"); p.add_argument("address")
    p = sub.add_parser("str"); p.add_argument("text"); p.add_argument("--wide", action="store_true"); p.add_argument("--max", type=int, default=20)
    p = sub.add_parser("dis"); p.add_argument("address"); p.add_argument("size", nargs="?", default="0x80")
    p = sub.add_parser("fn"); p.add_argument("address")
    p = sub.add_parser("call"); p.add_argument("address")
    args = parser.parse_args()

    path = resolve_exe(args.exe)
    image = PEImage.open(path)

    if args.command == "pat":
        hits = image.scan(args.pattern, args.section)
        print(f"{len(hits)} match(es)")
        for hit in hits[:50]:
            print(f"  {hit:#010x}")
    elif args.command == "rtti":
        mangled = args.name if args.name.startswith(".?") else f".?AV{args.name}@@"
        tables = image.rtti_vtables(mangled)
        if not tables:
            print(f"no vtable for {mangled}")
            return 1
        for vtable, offset in tables:
            entries = image.vtable_entries(vtable)
            print(f"{mangled}: vtable {vtable:#010x} (object offset {offset:#x}), {len(entries)} entries")
            for index, target in enumerate(entries[:args.entries]):
                print(f"  [{index:3d}] +{index * 4:#05x}  {target:#010x}")
    elif args.command == "vt":
        vtable = int(args.address, 16)
        for index, target in enumerate(image.vtable_entries(vtable, args.count)):
            print(f"  [{index:3d}] +{index * 4:#05x}  {target:#010x}")
    elif args.command == "xref":
        target = int(args.address, 16)
        for ref in image.xrefs(target):
            section = image.section_of(ref)
            print(f"  {ref:#010x}  {section.name if section else '?'}")
    elif args.command == "str":
        needle = args.text.encode("utf-16-le") if args.wide else args.text.encode("latin-1")
        shown = 0
        for name in (".rdata", ".data"):
            for hit in image.find_bytes(needle, name):
                if shown >= args.max:
                    break
                refs = image.xrefs(hit, (".text",))
                print(f"  {hit:#010x} {name}  refs: {', '.join(f'{r:#x}' for r in refs[:8]) or '-'}")
                shown += 1
    elif args.command == "dis":
        print(disassemble(path, int(args.address, 16), int(args.size, 0)))
    elif args.command == "fn":
        start = image.function_start(int(args.address, 16))
        print(f"{start:#010x}" if start else "not found")
    elif args.command == "call":
        for site in image.callers(int(args.address, 16)):
            start = image.function_start(site)
            print(f"  {site:#010x}  in {f'{start:#010x}' if start else '?'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
