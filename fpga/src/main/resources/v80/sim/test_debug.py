"""Exercise Rocket's real JTAG DTM with OpenOCD through the PF1 GPIO bits."""
import os
import logging
from pathlib import Path
import socket
import subprocess
import tempfile
import time

import cocotb
from cocotb.clock import Clock
from cocotb.triggers import ClockCycles
from cocotbext.axi import AxiBus, AxiRam


@cocotb.test()
async def halt_and_resume(dut):
    dut.aresetn.value = 0
    dut.control.value = 0
    dut.uart_rx.value = 1
    cocotb.start_soon(Clock(dut.clk, 20, units="ns").start())
    memories = {}
    for name in ("mem", "data"):
        ram = AxiRam(AxiBus.from_prefix(dut, name), dut.clk, dut.aresetn,
                     reset_active_level=False, size=1 << 48)
        ram.read_if.log.setLevel(logging.WARNING)
        ram.write_if.log.setLevel(logging.WARNING)
        memories[name] = ram
    await ClockCycles(dut.clk, 16)
    profile = (int(dut.status.value) >> 4) & 3
    memories["mem"].write(0x4000000000 if profile == 3 else 0x60000000000,
                          Path(os.environ["V80_PAYLOAD"]).read_bytes())
    dut.aresetn.value = 1
    await ClockCycles(dut.clk, 8)
    dut.control.value = 1
    await ClockCycles(dut.clk, 1000)
    cfg = Path(__file__).resolve().parents[1] / "openocd.cfg"
    with socket.create_server(("127.0.0.1", 0)) as server, tempfile.TemporaryFile() as log:
        port = server.getsockname()[1]
        commands = ("gdb_port disabled; tcl_port disabled; telnet_port disabled; init; "
                    "halt 10000; echo V80_HART_[riscv.cpu curstate]; echo [capture {reg pc}]; "
                    "resume; poll; echo V80_HART_[riscv.cpu curstate]; shutdown")
        process = subprocess.Popen([os.environ.get("OPENOCD", "openocd"), "-f", str(cfg),
                                    "-c", f"remote_bitbang port {port}", "-c", commands],
                                   stdout=log, stderr=subprocess.STDOUT)
        try:
            server.settimeout(10)
            conn, _ = server.accept()
            with conn:
                conn.settimeout(0.002)
                conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                deadline = time.monotonic() + 60
                while time.monotonic() < deadline:
                    try:
                        packet = conn.recv(8192)
                    except socket.timeout:
                        await ClockCycles(dut.clk, 8)
                        continue
                    if not packet:
                        break
                    for cmd in packet:
                        if 48 <= cmd <= 55:
                            pins = cmd - 48
                            dut.control.value = 1 | (pins & 4) >> 1 | (pins & 2) << 1 | (pins & 1) << 3
                            await ClockCycles(dut.clk, 2)
                        elif cmd == ord("R"):
                            conn.sendall(b"1" if int(dut.status.value) & 1 else b"0")
                        elif cmd == ord("Q"):
                            break
                    if packet.endswith(b"Q"):
                        break
                else:
                    raise TimeoutError("OpenOCD remote_bitbang session")
            rc = process.wait(timeout=10)
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
            log.seek(0)
            report = log.read().decode(errors="replace")
            dut._log.info("%s", report)
        assert rc == 0 and "V80_HART_halted" in report and "V80_HART_running" in report
        assert "pc (/" in report.lower() and "0x" in report.lower().split("pc (/", 1)[1]
