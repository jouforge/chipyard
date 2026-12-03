package chipyard.fpga.v80

import chisel3._
import chisel3.util.{Cat, MuxLookup, Queue}
import scala.collection.mutable.ArrayBuffer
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
  private val idlePorts = ArrayBuffer.empty[Bool]
  running := !inReset

  def referenceClockFreqMHz = getHarnessBinderClockFreqMHz
  def referenceClock = clock
  def referenceReset = reset.asBool || inReset
  def success = false.B

  // Present the native AMR address to the NoC while keeping software's view
  // identical for all three profiles. No burst crosses a 1 GiB bank boundary.
  def memoryPort(source: AXI4Bundle, name: String, system: Boolean): Unit = {
    val port = IO(new AXI4Bundle(source.params.copy(addrBits = 48))).suggestName(name)
    def translate(addr: UInt): UInt = {
      val bank = if (system) {
        (layout.systemBase >> 30).U(18.W)
      } else if (layout.dataHBM) {
        val index = addr(34, 30) - (layout.computeBase >> 30).U(5.W)
        val remap = layout.hbmPCs.zipWithIndex.collect {
          case (pc, i) if pc != i => i.U -> pc.U(5.W)
        }
        val pc = MuxLookup(index, index)(remap)
        Cat((layout.hbmBase >> 35).U(13.W), pc)
      } else {
        Mux(addr(30), ((layout.ddrBase >> 30) + 2).U(18.W), ((layout.ddrBase >> 30) + 1).U(18.W))
      }
      Cat(bank, addr(29, 0))
    }
    port <> source
    // On a host restart, finish transactions already accepted by the NoC.
    // Keep address VALID stable during backpressure and only forward write
    // data for bursts admitted to the address queue.
    withClockAndReset(clock, reset) {
      val reads = RegInit(0.U(5.W))
      val writes = RegInit(0.U(5.W))
      val bursts = RegInit(0.U(5.W))
      val acceptRead = run && !inReset && !reads.andR
      val acceptWrite = run && !inReset && !writes.andR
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
      // at an HBM NMU. Both ports address RAM, including the uncached banks.
      // Preserve the single-beat attributes and all cache allocation hints.
      port.ar.bits.cache := ar.io.deq.bits.cache | (ar.io.deq.bits.len.orR.asUInt << 1)
      port.aw.bits.cache := aw.io.deq.bits.cache | (aw.io.deq.bits.len.orR.asUInt << 1)
      port.w.valid := source.w.valid && bursts.orR
      source.w.ready := port.w.ready && bursts.orR
      reads := reads + ar.io.enq.fire - (port.r.fire && port.r.bits.last)
      writes := writes + aw.io.enq.fire - port.b.fire
      bursts := bursts + aw.io.enq.fire - (port.w.fire && port.w.bits.last)
      idlePorts += (!reads.orR && !writes.orR)
    }
  }

  ElaborationArtefacts.add("v80.tcl",
    s"set system_hbm ${if (layout.systemHBM) 1 else 0}\n" +
    s"set data_hbm ${if (layout.dataHBM) 1 else 0}\n" +
    s"set data_hbm_pcs {${if (layout.dataHBM) layout.hbmPCs.mkString(" ") else ""}}\n" +
    s"set clock_mhz $referenceClockFreqMHz\n")
  instantiateChipTops()
  require(idlePorts.size == 2, "V80 needs one system AXI port and one compute AXI port")
  when (run) { inReset := false.B }
    .elsewhen (idlePorts.reduce(_ && _)) { inReset := true.B }
}

class WithV80Ports extends HarnessBinder({
  case (th: V80FPGATestHarness, port: AXI4MemPort, _) =>
    th.memoryPort(port.io.bits, "mem", system = true)
  case (th: V80FPGATestHarness, port: AXI4MMIOPort, _) =>
    th.memoryPort(port.io.bits, "data", system = false)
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
