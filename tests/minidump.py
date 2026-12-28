"""Reads the parts of a minidump that the tests need."""

import struct

THREADS, MODULES, EXCEPTION = 3, 4, 6


class Minidump:
    def __init__(self, data):
        magic, _, count, directory = struct.unpack_from("<4sIII", data)
        assert magic == b"MDMP", "not a minidump"
        streams, sizes = {}, {}
        for i in range(count):
            kind, size, offset = struct.unpack_from("<III", data, directory + 12 * i)
            streams[kind] = offset
            sizes[kind] = size
        assert MODULES in streams and THREADS in streams, f"parts are missing: {len(data)} bytes, {count} places, sizes {sizes}, places {streams}"
        at, count = self.rows(data, streams[MODULES], sizes[MODULES], 108)
        self.modules = []
        for i in range(count):
            base, size, _, _, name = struct.unpack_from("<QIIII", data, at + 108 * i)
            length = struct.unpack_from("<I", data, name)[0]
            raw = data[name + 4 : name + 4 + length]
            try:
                text = raw.decode("utf-16-le")
            except UnicodeDecodeError as problem:
                raise AssertionError(f"module {i} at {base:#x} has a bad name at {name}, {length} bytes, after {self.modules[-2:]}: {raw[:300]!r}") from problem
            self.modules.append((base, size, text.replace("\\", "/").rsplit("/", 1)[-1]))
        at, count = self.rows(data, streams[THREADS], sizes[THREADS], 48)
        self.threads = [struct.unpack_from("<I", data, at + 48 * i)[0] for i in range(count)]
        self.code = self.address = self.crash_thread = None
        if EXCEPTION in streams:
            at = streams[EXCEPTION]
            self.crash_thread, _, self.code, _, _, self.address = struct.unpack_from("<IIIIQQ", data, at)
            size, context = struct.unpack_from("<II", data, at + 160)
            # The instruction where the thread stopped. The exception can hold the bad data address.
            machine = {1232: 248, 912: 264, 796: 264}.get(size)
            self.pc = struct.unpack_from("<Q", data, context + machine)[0] if machine else None

    @staticmethod
    def rows(data, at, size, row):
        """Where the rows of a list begin, and how many there are. On macOS four empty bytes can come first."""
        count = struct.unpack_from("<I", data, at)[0]
        padding = size - 4 - count * row
        assert padding in (0, 4), f"a list with {count} rows of {row} bytes has {size} bytes"
        return at + 4 + padding, count

    def module_at(self, address):
        for base, size, name in self.modules:
            if address is not None and base <= address < base + size:
                return name
        return None
