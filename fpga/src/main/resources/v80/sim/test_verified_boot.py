"""Exercise the host readback gate without a V80 or a QDMA driver."""
import hashlib
import importlib.util
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

spec = importlib.util.spec_from_file_location("v80", Path(__file__).resolve().parents[1] / "v80.py")
v80 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(v80)


class MemoryBoard:
    native = True
    system = 0x4000000000

    def __init__(self, size):
        self.capacity = size
        self.ram = bytearray(size)
        self.control = [0, 0, 2]
        self.serial = [0] * 4
        self.corrupt_last = False

    def stop(self):
        self.control[0] = 0

    def store(self, address, data):
        offset = address - self.system
        self.ram[offset:offset+len(data)] = data

    def load(self, address, length):
        offset = address - self.system
        data = self.ram[offset:offset+length]
        if self.corrupt_last and offset + length == self.capacity:
            data[-1] ^= 1
        return data


class VerifiedBootTest(unittest.TestCase):
    def test_readback_before_reset_release(self):
        payload = bytes(range(251)) * (v80.CHUNK // 251 + 2)
        digest = hashlib.sha256(payload).hexdigest()
        board = MemoryBoard(len(payload))
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "image"
            path.write_bytes(payload)
            board.corrupt_last = True
            with self.assertRaisesRegex(ValueError, "QDMA image digest mismatch"):
                v80.Board.boot(board, path, digest)
            self.assertEqual(board.control[0], 0)
            board.corrupt_last = False
            v80.Board.boot(board, path, digest)
            self.assertEqual(board.control[0], 1)
