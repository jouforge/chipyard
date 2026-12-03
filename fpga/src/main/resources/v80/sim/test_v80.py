"""Boot the board RTL through the host reset and physical NoC address windows."""
import itertools
import logging
import os
import struct
from pathlib import Path

import cocotb
from cocotb.clock import Clock
from cocotb.triggers import ClockCycles, FallingEdge, RisingEdge, Timer
from cocotbext.axi import AxiBus, AxiRam
from cocotbext.axi.memory import SparseMemory


@cocotb.test()
async def boot_and_compute(dut):
    dut.control.value = 0
    dut.aresetn.value = 0
    dut.uart_rx.value = 1
    cocotb.start_soon(Clock(dut.clk, 20, units="ns").start())
    backing = SparseMemory(1 << 48)
    memories = {}
    for name in ("mem", "data"):
        bus = AxiBus.from_prefix(dut, name)
        ram = AxiRam(bus, dut.clk, dut.aresetn, reset_active_level=False, size=1 << 48, mem=backing)
        memories[name] = ram
        for channel in (ram.write_if.aw_channel, ram.write_if.w_channel, ram.read_if.ar_channel):
            channel.set_pause_generator(itertools.cycle([0, 0, 1, 0]))
            channel.log.setLevel(logging.WARNING)
        ram.read_if.log.setLevel(logging.WARNING)
        ram.write_if.log.setLevel(logging.WARNING)

    bursts = set()

    async def check_nmu_channel(name, channel):
        valid, ready, mode, length, size, cache = (
            getattr(dut, f"{name}_{channel}{suffix}")
            for suffix in ("valid", "ready", "burst", "len", "size", "cache"))
        while True:
            await RisingEdge(dut.clk)
            if int(valid.value) and int(ready.value) and int(mode.value) == 1 and int(length.value) and int(size.value) < 4:
                assert int(cache.value) & 2, f"{name} {channel}: unsupported non-modifiable HBM NMU burst"
                bursts.add((name, channel))

    for name in memories:
        for channel in ("ar", "aw"):
            cocotb.start_soon(check_nmu_channel(name, channel))

    await ClockCycles(dut.clk, 12)
    dut.aresetn.value = 1
    await ClockCycles(dut.clk, 8)
    profile = (int(dut.status.value) >> 4) & 3
    assert profile == int(os.environ["V80_EXPECT_PROFILE"])
    ddr, hbm, gib = 0x60000000000, 0x4000000000, 1 << 30
    system = hbm if profile == 3 else ddr
    first = (ddr if profile == 1 else hbm) + gib
    second = ddr + 2*gib if profile == 1 else hbm + 17*gib
    backing.write(system, Path(os.environ["V80_PAYLOAD"]).read_bytes())

    async def wait_state(expected):
        for _ in range(2000):
            await ClockCycles(dut.clk, 100)
            if int.from_bytes(backing.read(first, 4), "little") == expected:
                return
        raise AssertionError(f"timed out waiting for mailbox state {expected}")

    # Stop the CPU while its instruction fetch is awaiting a NoC response.
    # The control status can acknowledge reset only after that response.
    responses = memories["mem"].read_if.r_channel
    responses.pause = True
    dut.control.value = 1
    for _ in range(3000):
        await ClockCycles(dut.clk, 1)
        if int(dut.mem_arvalid.value) and int(dut.mem_arready.value):
            break
    else:
        raise AssertionError("no instruction fetch")
    await ClockCycles(dut.clk, 2)
    dut.control.value = 0
    await ClockCycles(dut.clk, 32)
    assert int(dut.status.value) & 2
    responses.pause = False
    await ClockCycles(dut.clk, 64)
    assert not (int(dut.status.value) & 2)

    async def read_banner():
        banner = bytearray()
        for _ in b"Chipyard V80 ready\r\n":
            await FallingEdge(dut.uart_tx)
            await Timer(13020, units="ns")  # center of first data bit at 115200 baud
            byte = 0
            for bit in range(8):
                byte |= int(dut.uart_tx.value) << bit
                await Timer(8680, units="ns")
            assert int(dut.uart_tx.value) == 1
            banner.append(byte)
        assert banner == b"Chipyard V80 ready\r\n"

    for iteration, (length, target) in enumerate([(1, 1), (1041, 0), (127, 1)]):
        dut.control.value = 0
        await ClockCycles(dut.clk, 64)
        backing.write(first, bytes(32))
        banner = cocotb.start_soon(read_banner())
        dut.control.value = 1
        await wait_state(1)
        seed = 0x456789ab + iteration
        inputs = [(seed ^ (i * 1234567)) & 0xffffffff for i in range(length)]
        backing.write(first + 4096, struct.pack(f"<{length}I", *inputs))
        backing.write(first, struct.pack("<6IQ", 2, length, seed, 17 + iteration, 0, target, 0))
        await wait_state(3)
        assert int.from_bytes(backing.read(first + 16, 4), "little") == 17 + iteration
        output = second if target else first + (4 << 20)
        result = struct.unpack(f"<{length}I", backing.read(output + 4096, length*4))
        assert list(result) == [(word*33 + seed + i) & 0xffffffff for i, word in enumerate(inputs)]
        backing.write(first, struct.pack("<6IQ", 2, 0, seed, 55, 0, target, 0))
        await wait_state(4)
        assert int.from_bytes(backing.read(first + 16, 4), "little") == 55
        await cocotb.triggers.with_timeout(banner, 3, "ms")
    assert {("data", "ar"), ("data", "aw")} <= bursts

    # Reboot into a CPU probe. Independent PCIe-side signatures expose
    # high-address truncation, swapped channels and overlapping windows.
    dut.control.value = 0
    await ClockCycles(dut.clk, 64)
    assert not int(dut.status.value) & 2
    assert bool(int(dut.status.value) & 64) == (profile != 1)
    if profile == 1:
        banks = [first, second]
    else:
        pcs = [1, 17, *range(2, 17), 31, *range(18, 31)]
        if profile == 2:
            pcs.append(0)
        banks = [hbm + pc*gib for pc in pcs]
    for bank, base in enumerate(banks, 1):
        backing.write(base, struct.pack("<Q", bank))
        backing.write(base + gib - 8, struct.pack("<q", ~bank))
    backing.write(system, Path(os.environ["V80_BANK_PROBE"]).read_bytes())
    backing.write(first + 4096, struct.pack("<II", len(banks), 0))
    dut.control.value = 1
    for _ in range(1000):
        await ClockCycles(dut.clk, 100)
        done = int.from_bytes(backing.read(first + 4100, 4), "little")
        if done:
            assert done == 1, "Rocket read a signature from the wrong physical bank"
            break
    else:
        raise AssertionError("Rocket did not complete the compute bank probe")
    for bank, base in enumerate(banks, 1):
        assert backing.read(base, 8) == struct.pack("<q", ~bank)
        assert backing.read(base + gib - 8, 8) == struct.pack("<Q", bank)
    dut._log.info("Rocket read and wrote both ends of %d distinct compute banks", len(banks))
