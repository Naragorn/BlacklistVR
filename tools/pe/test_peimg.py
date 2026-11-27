"""Unit tests for tools/pe/peimg.py against a synthetic PE32 image.

Run: python3 -m unittest discover -s tools/pe -p 'test_*.py'
"""

import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from peimg import PEImage, compile_pattern, parse_sections  # noqa: E402

IMAGE_BASE = 0x400000


def build_image(text: bytes, rdata: bytes, data: bytes) -> bytes:
    """A minimal PE32 with .text at 0x1000, .rdata at 0x2000, .data at 0x3000."""
    header = bytearray(0x400)
    header[0:2] = b"MZ"
    struct.pack_into("<I", header, 0x3C, 0x80)
    header[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HH", header, 0x84, 0x14C, 3)  # machine, section count
    struct.pack_into("<H", header, 0x80 + 20, 0xE0)  # optional header size
    optional = 0x80 + 24
    struct.pack_into("<H", header, optional, 0x10B)
    struct.pack_into("<I", header, optional + 28, IMAGE_BASE)
    table = optional + 0xE0
    blobs = [(b".text", 0x1000, text), (b".rdata", 0x2000, rdata), (b".data", 0x3000, data)]
    offset = 0x400
    body = bytearray()
    for index, (name, rva, blob) in enumerate(blobs):
        padded = blob + b"\0" * (-len(blob) % 0x200)
        entry = table + index * 40
        header[entry:entry + len(name)] = name
        struct.pack_into("<IIII", header, entry + 8, len(blob), rva, len(padded), offset)
        body += padded
        offset += len(padded)
    return bytes(header) + bytes(body)


class PatternTest(unittest.TestCase):
    def test_wildcards_match_any_byte_including_newline(self):
        regex = compile_pattern("E8 ? ?? 0A")
        self.assertIsNotNone(regex.fullmatch(b"\xe8\x0a\xff\x0a"))
        self.assertIsNone(regex.fullmatch(b"\xe8\x0a\xff\x0b"))

    def test_regex_metacharacters_in_bytes_are_literal(self):
        regex = compile_pattern("2E 2A")  # '.' and '*'
        self.assertIsNotNone(regex.fullmatch(b".*"))
        self.assertIsNone(regex.fullmatch(b"ab"))

    def test_bad_tokens_are_refused(self):
        with self.assertRaises(ValueError):
            compile_pattern("E8 123")
        with self.assertRaises(ValueError):
            compile_pattern("")


class ImageTest(unittest.TestCase):
    def setUp(self):
        # .text: padding, a function prologue at +4, a second one at +0x20
        text = bytearray(0x40)
        text[0:4] = b"\xcc\xcc\xcc\xcc"
        text[4:7] = b"\x55\x8b\xec"
        text[7:12] = b"\x68" + struct.pack("<I", IMAGE_BASE + 0x3010)  # push offset string
        text[0x1F] = 0xC3
        text[0x20:0x23] = b"\x55\x8b\xec"
        # .data: a type descriptor at +0x00 (vftable ptr, spare, name) and a string at +0x10
        data = bytearray(0x40)
        name = b".?AVUThing@@\0"
        descriptor = IMAGE_BASE + 0x3000 + 0x20
        data[0x10:0x16] = b"Hello\0"
        data[0x28:0x28 + len(name)] = name
        # .rdata: locator at +0x00, then the locator pointer at +0x20 and two vtable slots
        rdata = bytearray(0x40)
        struct.pack_into("<IIII", rdata, 0, 0, 0, 0, descriptor)
        struct.pack_into("<I", rdata, 0x20, IMAGE_BASE + 0x2000)
        struct.pack_into("<II", rdata, 0x24, IMAGE_BASE + 0x1004, IMAGE_BASE + 0x1020)
        self.image = PEImage(build_image(bytes(text), bytes(rdata), bytes(data)))

    def test_sections_and_address_mapping(self):
        base, sections = parse_sections(self.image.data)
        self.assertEqual(base, IMAGE_BASE)
        self.assertEqual([s.name for s in sections], [".text", ".rdata", ".data"])
        self.assertEqual(self.image.va_to_offset(IMAGE_BASE + 0x1004), 0x404)
        self.assertEqual(self.image.offset_to_va(0x404), IMAGE_BASE + 0x1004)
        self.assertIsNone(self.image.va_to_offset(IMAGE_BASE + 0x9000))
        self.assertIsNone(self.image.offset_to_va(0x10))

    def test_scan_finds_every_match(self):
        self.assertEqual(self.image.scan("55 8B EC"), [IMAGE_BASE + 0x1004, IMAGE_BASE + 0x1020])
        self.assertEqual(self.image.scan("55 8B EC 68 ? ? ? ?"), [IMAGE_BASE + 0x1004])
        self.assertEqual(self.image.scan("DE AD BE EF"), [])

    def test_xrefs_and_strings(self):
        string = IMAGE_BASE + 0x3010
        self.assertEqual(self.image.cstring(string), "Hello")
        self.assertEqual(self.image.xrefs(string), [IMAGE_BASE + 0x1008])

    def test_rtti_vtable_lookup(self):
        tables = self.image.rtti_vtables(".?AVUThing@@")
        self.assertEqual(tables, [(IMAGE_BASE + 0x2024, 0)])
        self.assertEqual(self.image.vtable_entries(tables[0][0]), [IMAGE_BASE + 0x1004, IMAGE_BASE + 0x1020])
        self.assertEqual(self.image.rtti_vtables(".?AVMissing@@"), [])

    def test_callers_resolve_relative_calls(self):
        # the image has no call yet: patch one in at +0x10 that lands on +0x20
        data = bytearray(self.image.data)
        data[0x410:0x415] = b"\xe8" + struct.pack("<i", 0x20 - 0x15)
        image = PEImage(bytes(data))
        self.assertEqual(image.callers(IMAGE_BASE + 0x1020), [IMAGE_BASE + 0x1010])
        self.assertEqual(image.callers(IMAGE_BASE + 0x1004), [])

    def test_function_start(self):
        self.assertEqual(self.image.function_start(IMAGE_BASE + 0x100A), IMAGE_BASE + 0x1004)
        self.assertEqual(self.image.function_start(IMAGE_BASE + 0x1030), IMAGE_BASE + 0x1020)
        self.assertIsNone(self.image.function_start(IMAGE_BASE + 0x1002))

    def test_not_a_pe_is_refused(self):
        with self.assertRaises(ValueError):
            PEImage(b"ZM" + b"\0" * 0x100)


if __name__ == "__main__":
    unittest.main()
