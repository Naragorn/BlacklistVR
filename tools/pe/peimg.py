"""Read-only view of a 32-bit PE image for static reconnaissance.

Pure helpers (pattern compiling, address mapping, RTTI walking) so they can be
unit-tested without the game binary; see tools/pe/test_peimg.py.
"""

from __future__ import annotations

import re
import struct
from dataclasses import dataclass


@dataclass(frozen=True)
class Section:
    name: str
    va: int
    vsize: int
    offset: int
    rsize: int

    def contains(self, va: int) -> bool:
        return self.va <= va < self.va + max(self.vsize, self.rsize)


def compile_pattern(text: str) -> re.Pattern[bytes]:
    """Turn 'E8 ? ? ? ? 83 C4' into a byte regex. '?' and '??' match any byte."""
    parts = []
    for token in text.split():
        if token in ("?", "??"):
            parts.append(b".")
        else:
            if len(token) != 2:
                raise ValueError(f"bad pattern token: {token!r}")
            parts.append(re.escape(bytes([int(token, 16)])))
    if not parts:
        raise ValueError("empty pattern")
    return re.compile(b"".join(parts), re.DOTALL)


def parse_sections(data: bytes) -> tuple[int, list[Section]]:
    """Return (image_base, sections) of a PE32 file."""
    if data[:2] != b"MZ":
        raise ValueError("not an MZ file")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise ValueError("no PE signature")
    count = struct.unpack_from("<H", data, pe + 6)[0]
    opt_size = struct.unpack_from("<H", data, pe + 20)[0]
    opt = pe + 24
    magic = struct.unpack_from("<H", data, opt)[0]
    if magic != 0x10B:
        raise ValueError(f"not PE32 (magic {magic:#x})")
    image_base = struct.unpack_from("<I", data, opt + 28)[0]
    table = opt + opt_size
    sections = []
    for i in range(count):
        entry = table + i * 40
        name = data[entry:entry + 8].rstrip(b"\0").decode("latin-1")
        vsize, va, rsize, offset = struct.unpack_from("<IIII", data, entry + 8)
        sections.append(Section(name, image_base + va, vsize, offset, rsize))
    return image_base, sections


class PEImage:
    def __init__(self, data: bytes):
        self.data = data
        self.image_base, self.sections = parse_sections(data)

    @classmethod
    def open(cls, path: str) -> "PEImage":
        with open(path, "rb") as handle:
            return cls(handle.read())

    def section(self, name: str) -> Section:
        for section in self.sections:
            if section.name == name:
                return section
        raise KeyError(name)

    def section_of(self, va: int) -> Section | None:
        for section in self.sections:
            if section.contains(va):
                return section
        return None

    def va_to_offset(self, va: int) -> int | None:
        section = self.section_of(va)
        if section is None:
            return None
        delta = va - section.va
        if delta >= section.rsize:
            return None  # in the zero-filled tail, no file bytes
        return section.offset + delta

    def offset_to_va(self, offset: int) -> int | None:
        for section in self.sections:
            if section.offset <= offset < section.offset + section.rsize:
                return section.va + offset - section.offset
        return None

    def read(self, va: int, size: int) -> bytes:
        offset = self.va_to_offset(va)
        if offset is None:
            raise ValueError(f"{va:#x} has no file bytes")
        return self.data[offset:offset + size]

    def u32(self, va: int) -> int:
        return struct.unpack("<I", self.read(va, 4))[0]

    def cstring(self, va: int, limit: int = 512) -> str:
        raw = self.read(va, limit)
        return raw.split(b"\0", 1)[0].decode("latin-1")

    def is_code(self, va: int) -> bool:
        section = self.section_of(va)
        return section is not None and section.name == ".text"

    def scan(self, pattern: str, section: str = ".text") -> list[int]:
        """Every VA in the section where the pattern matches (overlaps included)."""
        target = self.section(section)
        regex = compile_pattern(pattern)
        blob = self.data[target.offset:target.offset + target.rsize]
        found = []
        position = 0
        while True:
            match = regex.search(blob, position)
            if match is None:
                break
            found.append(target.va + match.start())
            position = match.start() + 1
        return found

    def find_bytes(self, needle: bytes, section: str) -> list[int]:
        target = self.section(section)
        blob = self.data[target.offset:target.offset + target.rsize]
        found = []
        position = blob.find(needle)
        while position != -1:
            found.append(target.va + position)
            position = blob.find(needle, position + 1)
        return found

    def xrefs(self, va: int, sections: tuple[str, ...] = (".text", ".rdata", ".data")) -> list[int]:
        """Every place the 32-bit value `va` is stored (absolute references)."""
        needle = struct.pack("<I", va)
        found = []
        for name in sections:
            found.extend(self.find_bytes(needle, name))
        return found

    def callers(self, target: int, opcodes: tuple[int, ...] = (0xE8, 0xE9)) -> list[int]:
        """Every 'call rel32' / 'jmp rel32' in .text that lands on target."""
        text = self.section(".text")
        blob = self.data[text.offset:text.offset + text.rsize]
        found = []
        for opcode in opcodes:
            position = blob.find(bytes([opcode]))
            while position != -1 and position + 5 <= len(blob):
                rel = struct.unpack_from("<i", blob, position + 1)[0]
                if text.va + position + 5 + rel == target:
                    found.append(text.va + position)
                position = blob.find(bytes([opcode]), position + 1)
        return sorted(found)

    # --- MSVC RTTI -----------------------------------------------------

    def rtti_type_descriptor(self, mangled: str) -> int | None:
        """VA of the TypeDescriptor whose name is e.g. '.?AVUGameEngine@@'."""
        needle = mangled.encode("latin-1") + b"\0"
        for name in (".data", ".rdata"):
            for hit in self.find_bytes(needle, name):
                return hit - 8
        return None

    def rtti_vtables(self, mangled: str) -> list[tuple[int, int]]:
        """[(vtable VA, offset of this vtable in the object)] for a class."""
        descriptor = self.rtti_type_descriptor(mangled)
        if descriptor is None:
            return []
        tables = []
        for ref in self.find_bytes(struct.pack("<I", descriptor), ".rdata"):
            locator = ref - 12  # signature, offset, cdOffset, pTypeDescriptor
            try:
                signature, offset, _cd = struct.unpack("<III", self.read(locator, 12))
            except (ValueError, struct.error):
                continue
            if signature != 0:
                continue
            for slot in self.find_bytes(struct.pack("<I", locator), ".rdata"):
                first = self.u32(slot + 4)
                if self.is_code(first):
                    tables.append((slot + 4, offset))
        return sorted(set(tables))

    def vtable_entries(self, vtable: int, limit: int = 400) -> list[int]:
        entries = []
        for index in range(limit):
            try:
                target = self.u32(vtable + index * 4)
            except (ValueError, struct.error):
                break
            if not self.is_code(target):
                break
            if index and self._is_locator_slot(vtable + index * 4):
                break
            entries.append(target)
        return entries

    def _is_locator_slot(self, va: int) -> bool:
        # A following vtable starts right after a pointer to its locator in
        # .rdata; that pointer is not code, so the is_code check above already
        # ends the walk. Kept as a hook for images where the tables abut.
        return False

    def function_start(self, va: int, reach: int = 0x8000) -> int | None:
        """The entry of the function va lies in, by the compiler's layout: functions
        start on a 16-byte boundary, right after padding (int3), a return or a tail
        jump. The nearest such boundary at or before va. A heuristic - padding inside
        a function (before a jump table, say) would be taken for an entry."""
        offset = self.va_to_offset(va)
        if offset is None:
            return None
        low = max(offset - reach, 1)
        position = offset - ((va - 0) % 16)
        while position >= low:
            before = self.data[position - 1]
            ends_before = (
                before in (0xCC, 0xC3)
                or self.data[position - 3] == 0xC2
                or self.data[position - 5] == 0xE9
            )
            if ends_before and self.data[position] != 0xCC:
                return self.offset_to_va(position)
            position -= 16
        return None
