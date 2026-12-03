package chipyard.fpga.v80

import org.chipsalliance.cde.config.{Config, Field}
import freechips.rocketchip.devices.debug.DebugModuleKey
import freechips.rocketchip.resources.{DTSModel, DTSTimebase}
import freechips.rocketchip.subsystem.{ExtBus, ExtMem, MasterPortParams}
import testchipip.serdes.SerialTLKey

// The first two compute banks keep their original physical addresses.
// Place HBM PC 0 last so it can instead serve as cacheable system RAM.
case class V80Memory(systemHBM: Boolean, dataHBM: Boolean) {
  require(!systemHBM || dataHBM)
  val ddrBase = BigInt("60000000000", 16)
  val hbmBase = BigInt("4000000000", 16)
  val bankSize = BigInt(1) << 30
  val systemBase = if (systemHBM) hbmBase else ddrBase
  val computeBase = BigInt(1) << 32
  val dataBanks = if (!dataHBM) 2 else if (systemHBM) 31 else 32
  val hbmPCs = (0 until dataBanks).map {
    case 0 => 1
    case 1 => 17
    case 17 => 31
    case 31 => 0
    case bank => bank
  }
  val profile = if (systemHBM) 3 else if (dataHBM) 2 else 1
}
case object V80MemoryKey extends Field[V80Memory]

class WithV80Memory(systemHBM: Boolean, dataHBM: Boolean) extends Config((site, here, up) => {
  case V80MemoryKey => V80Memory(systemHBM, dataHBM)
  case DTSModel => "chipyard,v80"
  case DTSTimebase => BigInt(1000000)
  case SerialTLKey => Nil
  case ExtMem => up(ExtMem, site).map { port =>
    port.copy(master = port.master.copy(base = 0x80000000L,
      size = site(V80MemoryKey).bankSize, idBits = 4))
  }
  case ExtBus =>
    val layout = site(V80MemoryKey)
    Some(MasterPortParams(base = layout.computeBase, size = layout.dataBanks * layout.bankSize,
      beatBytes = 8, idBits = 4, executable = false))
})

class WithV80Tweaks extends Config(
  // Keep DMI logic on the SoC clock. The ASIC debug gate otherwise creates
  // a second FPGA clock tree on paths between the control bus and debug RAM.
  new Config((site, here, up) => {
    case DebugModuleKey => up(DebugModuleKey, site).map(_.copy(clockGate = false))
  }) ++
  new WithV80Ports ++
  new chipyard.config.WithNoTileClockGaters ++
  new testchipip.soc.WithNoScratchpads ++
  new chipyard.harness.WithAllClocksFromHarnessClockInstantiator ++
  new chipyard.harness.WithHarnessBinderClockFreqMHz(50) ++
  new chipyard.config.WithUniformBusFrequencies(50) ++
  new freechips.rocketchip.subsystem.WithoutTLMonitors
)

class RocketV80Config extends Config(new WithV80Memory(false, true) ++ new WithV80ReferenceVector ++ new WithV80Tweaks ++ new chipyard.RocketConfig)
class RocketV80DDRConfig extends Config(new WithV80Memory(false, false) ++ new WithV80ReferenceVector ++ new WithV80Tweaks ++ new chipyard.RocketConfig)
class RocketV80HBMConfig extends Config(new WithV80Memory(true, true) ++ new WithV80ReferenceVector ++ new WithV80Tweaks ++ new chipyard.RocketConfig)
