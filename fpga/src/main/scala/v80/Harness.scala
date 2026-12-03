package chipyard.fpga.v80

import chisel3._
import chisel3.util.Queue
import org.chipsalliance.cde.config.Parameters
import freechips.rocketchip.amba.axi4.AXI4Bundle
import freechips.rocketchip.util.ElaborationArtefacts
import chipyard.harness.{HarnessBinder, HasHarnessInstantiators}
import chipyard.iobinders._

class V80FPGATestHarness(implicit val p: Parameters) extends Module with HasHarnessInstantiators {
  private val layout = p(V80MemoryKey)
  val uartRx = IO(Input(Bool())).suggestName("uartRx")
  val uartTx = IO(Output(Bool())).suggestName("uartTx")
  val tck = IO(Input(Clock())).suggestName("tck")
  val tdi = IO(Input(Bool())).suggestName("tdi")
  val tms = IO(Input(Bool())).suggestName("tms")
  val tdo = IO(Output(Bool())).suggestName("tdo")
  val profile = IO(Output(UInt(2.W))).suggestName("profile")
  profile := layout.profile.U

  val run = IO(Input(Bool())).suggestName("run")
  val running = IO(Output(Bool())).suggestName("running")
  private val inReset = RegInit(true.B)
  private var memoryIdle: Option[Bool] = None
  running := !inReset

  def referenceClockFreqMHz = getHarnessBinderClockFreqMHz
  def referenceClock = clock
  def referenceReset = reset.asBool || inReset
  def success = false.B

  def memoryPort(source: AXI4Bundle): Unit = {
    require(memoryIdle.isEmpty, "V80 requires exactly one AXI4 memory channel")
    val port = IO(new AXI4Bundle(source.params.copy(addrBits = 48))).suggestName("mem")
    def translate(addr: UInt): UInt = (addr + (layout.nocBase - layout.rocketBase).U(48.W))
    port <> source
    // On a host restart, finish transactions already accepted by the NoC.
    // Keep address VALID stable during backpressure and only forward write
    // data for bursts admitted to the address queue.
    withClockAndReset(clock, reset) {
      val reads = RegInit(0.U(5.W))
      val writes = RegInit(0.U(5.W))
      val bursts = RegInit(0.U(5.W))
      // The HBM NMU routes a single AXI port to 32 independent destinations.
      // Admit one burst until its RLAST or B handshake, including queued addresses.
      val (readCredit, writeCredit) = if (layout.useHBM) {
        val idle = !reads.orR && !writes.orR
        val preferWrite = RegInit(false.B)
        when (source.ar.fire) { preferWrite := true.B }
          .elsewhen (source.aw.fire) { preferWrite := false.B }
        (idle && (!source.aw.valid || !preferWrite),
         idle && (!source.ar.valid || preferWrite))
      } else {
        (!reads.andR, !writes.andR)
      }
      val acceptRead = run && !inReset && readCredit
      val acceptWrite = run && !inReset && writeCredit
      val ar = Module(new Queue(chiselTypeOf(source.ar.bits), 2))
      val aw = Module(new Queue(chiselTypeOf(source.aw.bits), 2))
      ar.io.enq.bits := source.ar.bits
      aw.io.enq.bits := source.aw.bits
      ar.io.enq.valid := source.ar.valid && acceptRead
      aw.io.enq.valid := source.aw.valid && acceptWrite
      source.ar.ready := ar.io.enq.ready && acceptRead
      source.aw.ready := aw.io.enq.ready && acceptWrite
      port.ar <> ar.io.deq
      port.aw <> aw.io.deq
      port.ar.bits.addr := translate(ar.io.deq.bits.addr)
      port.aw.bits.addr := translate(aw.io.deq.bits.addr)
      // PG313 requires modifiable INCR bursts for beats smaller than 16 B
      // at an HBM NMU. The interface addresses ordinary RAM.
      // Preserve the single-beat attributes and all cache allocation hints.
      port.ar.bits.cache := ar.io.deq.bits.cache | (ar.io.deq.bits.len.orR.asUInt << 1)
      port.aw.bits.cache := aw.io.deq.bits.cache | (aw.io.deq.bits.len.orR.asUInt << 1)
      port.w.valid := source.w.valid && bursts.orR
      source.w.ready := port.w.ready && bursts.orR
      reads := reads + ar.io.enq.fire - (port.r.fire && port.r.bits.last)
      writes := writes + aw.io.enq.fire - port.b.fire
      bursts := bursts + aw.io.enq.fire - (port.w.fire && port.w.bits.last)
      memoryIdle = Some(!reads.orR && !writes.orR)
    }
  }

  ElaborationArtefacts.add("v80.tcl",
    s"set use_hbm ${if (layout.useHBM) 1 else 0}\n" +
    s"set clock_mhz $referenceClockFreqMHz\n")
  instantiateChipTops()
  require(memoryIdle.isDefined, "V80 requires an AXI4 memory port")
  when (run) { inReset := false.B }
    .elsewhen (memoryIdle.get) { inReset := true.B }
}

class WithV80Ports extends HarnessBinder({
  case (th: V80FPGATestHarness, port: AXI4MemPort, _) =>
    th.memoryPort(port.io.bits)
  case (th: V80FPGATestHarness, port: UARTPort, _) =>
    port.io.rxd := th.uartRx
    th.uartTx := port.io.txd
  case (th: V80FPGATestHarness, port: JTAGPort, _) =>
    port.io.TCK := th.tck
    port.io.TDI := th.tdi
    port.io.TMS := th.tms
    port.io.reset.foreach(_ := th.referenceReset.asBool)
    th.tdo := port.io.TDO
  case (_: V80FPGATestHarness, port: CustomBootPort, _) =>
    // The host loads RAM before releasing reset. Use TestChipIP's
    // BootAddrReg + MSIP sequence to enter the payload with hartid and DTB.
    port.io := true.B
})
