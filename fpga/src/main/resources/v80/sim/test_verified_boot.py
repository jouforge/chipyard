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
    def test_external_weights_verified_in_separate_range(self):
        class SparseBoard(MemoryBoard):
            def __init__(self):
                super().__init__(0)
                self.capacity = 32 * v80.GIB
                self.pages = {}

            def store(self, address, data):
                self.pages[address] = data

            def load(self, address, length):
                return self.pages[address][:length]

        board = SparseBoard()
        with TemporaryDirectory() as tmp:
            image, weights = Path(tmp) / "linux", Path(tmp) / "weights"
            image.write_bytes(b"linux")
            weights.write_bytes(b"weights")
            kernel_digest = hashlib.sha256(image.read_bytes()).hexdigest()
            weights_digest = hashlib.sha256(weights.read_bytes()).hexdigest()
            with self.assertRaisesRegex(ValueError, "both build digests"):
                v80.Board.boot(board, image, None, weights, weights_digest)
            with self.assertRaisesRegex(ValueError, "digest mismatch"):
                v80.Board.boot(board, image, kernel_digest, weights, "0" * 64)
            self.assertEqual(board.control[0], 0)
            v80.Board.boot(board, image, kernel_digest, weights, weights_digest)
            self.assertEqual(board.control[0], 1)
            self.assertEqual(board.pages, {board.system: b"linux",
                                          board.system + 30 * v80.GIB: b"weights"})
            with weights.open("ab") as stream:
                stream.truncate(2 * v80.GIB + 1)
            with self.assertRaisesRegex(ValueError, "does not fit"):
                v80.Board.boot(board, image, kernel_digest, weights, weights_digest)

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
