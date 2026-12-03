"""Exercise the physical mapping and reset drain with a single native AXI RAM."""
import itertools
import logging
import os
import struct
from pathlib import Path

import cocotb
from cocotb.clock import Clock
from cocotb.triggers import ClockCycles, FallingEdge, RisingEdge, Timer, with_timeout
from cocotbext.axi import AxiBus, AxiRam


@cocotb.test()
async def boot_and_probe(dut):
    dut.control.value = 0
    dut.aresetn.value = 0
    dut.uart_rx.value = 1
    cocotb.start_soon(Clock(dut.clk, 20, units="ns").start())
    ram = AxiRam(AxiBus.from_prefix(dut, "mem"), dut.clk, dut.aresetn,
                 reset_active_level=False, size=1 << 48)
    for interface in (ram.read_if, ram.write_if):
        interface.log.setLevel(logging.WARNING)
    for channel in (ram.write_if.aw_channel, ram.write_if.w_channel, ram.read_if.ar_channel):
        channel.set_pause_generator(itertools.cycle([0, 0, 1, 0]))
    await ClockCycles(dut.clk, 12)
    dut.aresetn.value = 1
    await ClockCycles(dut.clk, 8)
    status = int(dut.status.value)
    profile = (status >> 4) & 3
    assert status >> 8 == 0x435939 and profile == int(os.environ["V80_EXPECT_PROFILE"])
    base = 0x4000000000 if profile == 3 else 0x60000000000
    gib = 1 << 30

    async def check_addresses(channel):
        valid, ready, addr, size, length, cache = (
            getattr(dut, f"mem_{channel}{field}") for field in ("valid","ready","addr","size","len","cache"))
        while True:
            await RisingEdge(dut.clk)
            if int(valid.value) and int(ready.value):
                assert base <= int(addr.value) < base + 32 * gib
                if int(length.value) and int(size.value) < 4:
                    assert int(cache.value) & 2
    for channel in ("ar","aw"):
        cocotb.start_soon(check_addresses(channel))

    ram.write(base, Path(os.environ["V80_BANK_PROBE"]).read_bytes())
    for pc in range(32):
        start = base + pc * gib
        ram.write(start + (0x100000 if pc == 0 else 0), struct.pack("<Q", pc + 1))
        ram.write(start + gib - 8, struct.pack("<q", ~(pc + 1)))

    responses = ram.read_if.r_channel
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
    assert not int(dut.status.value) & 2

    dut.control.value = 1
    await with_timeout(FallingEdge(dut.uart_tx), 6, "ms")
    await Timer(13020, units="ns")
    result = 0
    for bit in range(8):
        result |= int(dut.uart_tx.value) << bit
        await Timer(8680, units="ns")
    assert int(dut.uart_tx.value) == 1 and result == ord("P")
