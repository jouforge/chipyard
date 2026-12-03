package chipyard.fpga.v80

import chisel3._
import chisel3.util._
import org.chipsalliance.cde.config.{Config, Parameters}
import freechips.rocketchip.diplomacy._
import freechips.rocketchip.regmapper.RegField
import freechips.rocketchip.resources.SimpleDevice
import freechips.rocketchip.subsystem.SBUS
import freechips.rocketchip.tilelink._
import testchipip.soc.{SubsystemInjector, SubsystemInjectorKey}

// A replaceable TileLink master for exercising the compute data banks.
// The fixed buffer windows keep a malformed descriptor out of system RAM.
case object V80VectorInjector extends SubsystemInjector((params, subsystem) => {
  implicit val p: Parameters = params
  val bus = subsystem.locateTLBusWrapper(SBUS)
  bus {
    val device = new SimpleDevice("vector", Seq("chipyard,v80-reference-vector"))
    val csr = TLRegisterNode(Seq(AddressSet(0x40010000, 4095)), device, "registers", beatBytes = bus.beatBytes)
    val client = TLClientNode(Seq(TLMasterPortParameters.v1(Seq(
      TLMasterParameters.v1(name = "v80-vector", sourceId = IdRange(0, 1))))))
    bus.coupleTo("v80-vector-control") { csr := TLFragmenter(bus, Some("V80Vector")) := _ }
    bus.coupleFrom("v80-vector-data") { _ := TLBuffer() := TLWidthWidget(8) := client }
    InModuleBody {
      val (tl, edge) = client.out.head
      require(tl.a.bits.data.getWidth == 64)
      val idle :: readRequest :: readData :: writeData :: writeAck :: Nil = Enum(5)
      val state = RegInit(idle)
      val start = Wire(Decoupled(UInt(32.W)))
      val seedReg = RegInit(0.U(32.W))
      val bankReg = RegInit(0.U(1.W))
      val elapsed = RegInit(0.U(64.W))
      val failed = RegInit(false.B)
      val busy = state =/= idle
      csr.regmap(
        0x00 -> Seq(RegField.r(2, Cat(failed, busy))),
        0x04 -> Seq(RegField(32, seedReg)),
        0x08 -> Seq(RegField(1, bankReg)),
        0x0c -> Seq(RegField.w(32, start)),
        0x10 -> Seq(RegField.r(64, elapsed)))

      val seed = Reg(UInt(32.W))
      val bank = Reg(UInt(1.W))
      val remaining = Reg(UInt(21.W))
      val index = Reg(UInt(21.W))
      val beat = RegInit(0.U(3.W))
      val line = Reg(Vec(8, UInt(64.W)))
      val burst = remaining >= 16.U
      val lgSize = Mux(burst, 6.U, 2.U)
      val count = Mux(burst, 16.U, 1.U)
      val offset = index << 2
      val input = "h100001000".U + offset
      val output = Mux(bank.asBool, "h140001000".U, "h100401000".U) + offset

      start.ready := !busy
      when (start.fire) {
        failed := start.bits === 0.U || start.bits > (1 << 20).U
        when (start.bits =/= 0.U && start.bits <= (1 << 20).U) {
          seed := seedReg
          bank := bankReg
          remaining := start.bits
          index := 0.U
          beat := 0.U
          elapsed := 0.U
          state := readRequest
        }
      }
      when (busy) { elapsed := elapsed + 1.U }

      val read = edge.Get(0.U, input, lgSize)._2
      val write = edge.Put(0.U, output, lgSize, line(beat))._2
      tl.a.valid := state === readRequest || state === writeData
      tl.a.bits := Mux(state === readRequest, read, write)
      tl.d.ready := state === readData || state === writeAck
      tl.b.ready := true.B
      tl.c.valid := false.B
      tl.c.bits := DontCare
      tl.e.valid := false.B
      tl.e.bits := DontCare

      when (state === readRequest && tl.a.fire) { state := readData }
      when (state === readData && tl.d.fire) {
        // Small Gets use the addressed lane of the 64-bit TileLink beat.
        val evenIndex = (index & "h1ffffe".U) + (beat << 1)
        def transform(word: UInt, wordIndex: UInt) = (word * 33.U + seed + wordIndex)(31, 0)
        line(beat) := Cat(transform(tl.d.bits.data(63, 32), evenIndex + 1.U),
                          transform(tl.d.bits.data(31, 0), evenIndex))
        val bad = tl.d.bits.denied || tl.d.bits.corrupt
        when (bad) { failed := true.B }
        when (!burst || beat === 7.U) {
          state := Mux(bad || failed, idle, writeData)
          beat := 0.U
        }.otherwise { beat := beat + 1.U }
      }
      when (state === writeData && tl.a.fire) {
        when (!burst || beat === 7.U) {
          state := writeAck
          beat := 0.U
        }.otherwise { beat := beat + 1.U }
      }
      when (state === writeAck && tl.d.fire) {
        failed := tl.d.bits.denied || tl.d.bits.corrupt
        remaining := remaining - count
        index := index + count
        state := Mux(remaining === count || tl.d.bits.denied || tl.d.bits.corrupt, idle, readRequest)
      }
    }
  }
})

class WithV80ReferenceVector extends Config((site, here, up) => {
  case SubsystemInjectorKey => up(SubsystemInjectorKey) + V80VectorInjector
})
