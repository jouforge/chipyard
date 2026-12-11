#!/usr/bin/env python3
"""Operate a Chipyard V80 application using AMR user PF1 and a QDMA MM queue."""
import argparse
import contextlib
import fcntl
import hashlib
import mmap
import os
from pathlib import Path
import random
import re
import select
import socket
import struct
import sys
import termios
import time
import tty

CONTROL = 0x100000
CONSOLE = 0x110000
DDR = 0x60000000000
HBM = 0x4000000000
GIB = 1 << 30
CHUNK = 256 << 10
MAX_WORDS = 1 << 20
DESCRIPTOR = struct.Struct("<6IQ")


class Board(contextlib.ExitStack):
    def __init__(self, bdf, dma=False):
        super().__init__()
        if not re.fullmatch(r"[a-f0-9]{4}:[a-f0-9]{2}:[01][a-f0-9]\.1", bdf):
            raise ValueError("specify the full user PF1 BDF")
        pci = Path("/sys/bus/pci/devices") / bdf
        try:
            if ((pci / "vendor").read_text().strip(), (pci / "device").read_text().strip()) != ("0x10ee", "0x50b5"):
                raise ValueError(f"{bdf} is not a V80 AMR user PF")
            self.bar = self.enter_context((pci / "resource2").open("r+b", buffering=0))
            self.control = self.map_words(self.bar, CONTROL)
            status = self.control[2]
            self.profile = (status >> 4) & 3
            self.native = status >> 8 == 0x435939
            if self.profile == 0 or (self.native and self.profile not in (1, 3)) or status >> 8 not in (0x435938, 0x435939):
                raise ValueError(f"unexpected Chipyard ID at PF1 BAR2: {status:#010x}")
            self.serial = self.map_words(self.bar, CONSOLE)
            self.system = HBM if self.profile == 3 else DDR
            self.capacity = 32 * GIB if self.native else GIB
            if self.native:
                self.banks = []
            elif self.profile == 1:
                self.banks = [DDR + GIB, DDR + 2*GIB]
            elif status & (1 << 6):
                remap = {0: 1, 1: 17, 17: 31, 31: 0}
                count = 32 if self.profile == 2 else 31
                self.banks = [HBM + remap.get(i, i)*GIB for i in range(count)]
            else:
                self.banks = [HBM + GIB, HBM + 17*GIB]
            if not self.native:
                self.first, self.second = self.banks[:2]
            if dma:
                queues = list(pci.glob("qdma-pf/qdma*-MM-0"))
                if len(queues) != 1:
                    raise RuntimeError(f"start one bidirectional MM queue 0 for {bdf}")
                self.queue = self.enter_context((Path("/dev") / queues[0].name).open("r+b", buffering=0))
                fcntl.flock(self.queue, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BaseException:
            self.close()
            raise

    def map_words(self, bar, offset):
        area = self.enter_context(mmap.mmap(bar.fileno(), 4096, offset=offset))
        words = memoryview(area).cast("I")
        self.callback(words.release)
        return words

    def store(self, address, data):
        data = memoryview(data)
        while data:
            n = os.pwrite(self.queue.fileno(), data[:CHUNK], address)
            if n <= 0:
                raise OSError(f"DMA write stopped at {address:#x}")
            address += n
            data = data[n:]

    def load(self, address, length):
        result = bytearray()
        while len(result) != length:
            block = os.pread(self.queue.fileno(), min(CHUNK, length-len(result)), address+len(result))
            if not block:
                raise OSError(f"DMA read stopped at {address+len(result):#x}")
            result.extend(block)
        return result

    def lock_register(self, offset):
        fcntl.lockf(self.bar.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB, 1, offset)

    def stop(self):
        self.control[0] = 0
        wait_for(lambda: not (self.control[2] & 2), 5, "Rocket reset")

    def memory_test(self):
        if self.control[2] & 2:
            raise ValueError("hold Rocket in reset with the stop command before testing system RAM")
        rng = random.Random(0x563830)
        bases = range(self.system, self.system + self.capacity, GIB) if self.native else [self.system, *self.banks]
        pages = [base + offset for base in bases
                 for offset in (0, GIB - 4096)]
        saved = {page: self.load(page, 4096) for page in pages}
        expected = {page: rng.randbytes(4096) for page in pages}
        with contextlib.ExitStack() as restore:
            for page in pages:
                restore.callback(self.store, page, saved[page])
                self.store(page, expected[page])
            for page in pages:
                if self.load(page, 4096) != expected[page]:
                    raise ValueError(f"address or data mismatch at NoC address {page:#x}")
        print(f"PASS profile={self.profile} first and last 4 KiB of {len(bases)} physical GiB windows")

    def boot(self, path, expected_sha256=None, weights=None, weights_sha256=None):
        images = [(path, self.system, self.capacity, expected_sha256)]
        if weights is not None:
            if not self.native or self.capacity != 32 * GIB or not weights_sha256 or not expected_sha256:
                raise ValueError("external weights require native 32 GiB RAM and both build digests")
            images = [(path, self.system, 30 * GIB, expected_sha256),
                      (weights, self.system + 30 * GIB, 2 * GIB, weights_sha256)]
        elif weights_sha256 is not None:
            raise ValueError("weights digest requires a weights image")
        for image, _, capacity, digest in images:
            if not 0 < image.stat().st_size <= capacity:
                raise ValueError(f"{image} does not fit the selected RAM range")
            if digest is not None and not re.fullmatch(r"[0-9a-fA-F]{64}", digest):
                raise ValueError("expected a 64-digit SHA-256 digest")
        self.stop()
        if not self.native:
            self.store(self.first, bytes(DESCRIPTOR.size))
        for image, address, capacity, digest in images:
            upload(self, image, address, capacity, digest)
        self.serial[3] = 3  # reset both UART Lite FIFOs before the next boot
        self.control[0] = 1
        wait_for(lambda: self.control[2] & 2, 5, "Rocket reset release")

    def test(self, words, target, timeout):
        if self.native:
            raise ValueError("the mailbox test requires a legacy split-memory PDI; use the native RAM payload")
        rng = random.Random()
        seed, cookie = rng.getrandbits(32), rng.getrandbits(32)
        values = [rng.getrandbits(32) for _ in range(words)]
        payload = struct.pack(f"<{words}I", *values)
        wait_for(lambda: int.from_bytes(self.load(self.first, 4), "little") in (1, 3, 4),
                 timeout, "worker ready")
        start = time.perf_counter()
        self.store(self.first + 4096, payload)
        write_sec = time.perf_counter() - start
        desc = DESCRIPTOR.pack(2, words, seed, cookie, 0, target, 0)
        self.store(self.first + 4, desc[4:])
        self.store(self.first, desc[:4])  # publish only after data and descriptor are visible

        def finished():
            state, _, _, _, completed, _, elapsed = DESCRIPTOR.unpack(self.load(self.first, DESCRIPTOR.size))
            if state == 4 and completed == cookie:
                raise RuntimeError(f"worker rejected request {cookie:#x}")
            return elapsed if state == 3 and completed == cookie else None

        elapsed = wait_for(finished, timeout, "reference computation")
        address = self.second + 4096 if target else self.first + 4096 + MAX_WORDS*4
        start = time.perf_counter()
        result = self.load(address, len(payload))
        read_sec = time.perf_counter() - start
        for i, (word,) in enumerate(struct.iter_unpack("<I", result)):
            expected = (values[i]*33 + seed + i) & 0xffffffff
            if word != expected:
                raise ValueError(f"word {i}: expected {expected:#x}, read {word:#x}")
        print(f"PASS profile={self.profile} words={words} destination={target} cookie={cookie:#x} "
              f"H2C_MiB/s={len(payload)/(1<<20)/write_sec:.2f} "
              f"C2H_MiB/s={len(payload)/(1<<20)/read_sec:.2f} engine_cycles={elapsed} "
              f"engine_read_write_MiB/s={2*len(payload)*50_000_000/elapsed/(1<<20):.2f}")


def upload(board, image, address, capacity, expected_sha256):
    size = image.stat().st_size
    if not 0 < size <= capacity:
        raise ValueError(f"{image} does not fit the selected RAM range")
    offset = 0
    with image.open("rb") as payload:
        while block := payload.read(CHUNK):
            if offset + len(block) > size:
                raise OSError("payload grew during upload")
            board.store(address + offset, block)
            offset += len(block)
    if offset != size:
        raise OSError("payload size changed during upload")
    if expected_sha256 is not None:
        start = time.monotonic()
        digest = hashlib.sha256()
        for offset in range(0, size, CHUNK):
            digest.update(board.load(address + offset, min(CHUNK, size - offset)))
        actual = digest.hexdigest()
        if actual != expected_sha256.lower():
            raise ValueError(f"QDMA image digest mismatch: {actual}; Rocket held in reset")
        print(f"QDMA_READBACK_PASS bytes={size} sha256={actual} seconds={time.monotonic()-start:.3f}", flush=True)


def wait_for(check, timeout, operation, interval=0.005):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        value = check()
        if value:
            return value
        time.sleep(interval)
    raise TimeoutError(operation)


def console(board):
    fd = sys.stdin.fileno()
    old = termios.tcgetattr(fd) if os.isatty(fd) else None
    if old:
        tty.setraw(fd)
    try:
        while True:
            while board.serial[2] & 1:
                os.write(sys.stdout.fileno(), bytes([board.serial[0] & 255]))
            if select.select([fd], [], [], 0.001)[0]:
                char = os.read(fd, 1)
                if char in (b"", b"\x1d"):
                    return
                wait_for(lambda: not (board.serial[2] & 8), 2, "UART TX space")
                board.serial[1] = char[0]
    finally:
        if old:
            termios.tcsetattr(fd, termios.TCSADRAIN, old)


def debug(board, port):
    # OpenOCD remote_bitbang protocol. The CPU reset is independent of TAP reset.
    run = board.control[0] & 1
    with socket.create_server(("127.0.0.1", port)) as server:
        conn, _ = server.accept()
        with conn:
            while data := conn.recv(4096):
                for cmd in data:
                    if 48 <= cmd <= 55:
                        pins = cmd - 48  # TCK, TMS, TDI in bits 2..0
                        board.control[0] = run | (pins & 4) >> 1 | (pins & 2) << 1 | (pins & 1) << 3
                    elif cmd == ord("R"):
                        conn.sendall(b"1" if board.control[2] & 1 else b"0")
                    elif cmd == ord("Q"):
                        return


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bdf", required=True, help="PF1 PCI address, e.g. 0000:41:00.1")
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("info")
    sub.add_parser("stop", help="drain outstanding memory transactions and hold Rocket in reset")
    sub.add_parser("memory-test", help="check each memory window while Rocket is stopped")
    boot = sub.add_parser("boot")
    boot.add_argument("payload", type=Path)
    boot.add_argument("--sha256", help="verify the uploaded image by QDMA readback before releasing reset")
    boot.add_argument("--weights", type=Path, help="external model filesystem for the external Qwen workload")
    boot.add_argument("--weights-sha256", help="build digest of the model filesystem")
    boot.add_argument("--expect", help="wait for this UART string after releasing reset")
    boot.add_argument("--timeout", type=float, default=120)
    test = sub.add_parser("test")
    test.add_argument("--words", type=int, default=16384)
    test.add_argument("--destination", type=int, choices=[0, 1], default=1)
    test.add_argument("--timeout", type=float, default=60)
    sub.add_parser("console", help="bidirectional console, Ctrl-] exits")
    sub.add_parser("debug").add_argument("--port", type=int, default=9824)
    args = parser.parse_args()
    with Board(args.bdf, dma=args.command in ("boot", "test", "memory-test")) as board:
        if args.command in ("boot", "stop", "memory-test", "debug"):
            board.lock_register(CONTROL)
        if args.command == "console" or (args.command == "boot" and args.expect):
            board.lock_register(CONSOLE)
        if args.command == "info":
            if board.native:
                print(f"profile={board.profile} RAM={'HBM' if board.profile == 3 else 'DDR4'} "
                      f"rocket_base=0x80000000 noc_base={board.system:#x} size_GiB={board.capacity // GIB}")
                return
            print(f"profile={board.profile} system={board.system:#x} bank0={board.first:#x} bank1={board.second:#x} "
                  f"compute_GiB={len(board.banks)}")
        elif args.command == "boot":
            board.boot(args.payload, args.sha256, args.weights, args.weights_sha256)
            if args.expect:
                pattern = args.expect.encode()
                recent = bytearray()
                def uart_match():
                    while board.serial[2] & 1:
                        char = bytes([board.serial[0] & 255])
                        os.write(sys.stdout.fileno(), char)
                        recent.extend(char)
                        del recent[:-len(pattern)]
                        if recent == pattern:
                            return True
                    return False
                wait_for(uart_match, args.timeout, f"UART: {args.expect}", interval=0.0002)
        elif args.command == "stop":
            board.stop()
        elif args.command == "memory-test":
            board.memory_test()
        elif args.command == "test":
            if not 1 <= args.words <= MAX_WORDS:
                parser.error(f"words must be between 1 and {MAX_WORDS}")
            board.test(args.words, args.destination, args.timeout)
        elif args.command == "console":
            console(board)
        else:
            debug(board, args.port)


if __name__ == "__main__":
    main()
