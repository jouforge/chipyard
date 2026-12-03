package chipyard.fpga.v80

import org.chipsalliance.cde.config.{Config, Field}
import freechips.rocketchip.devices.debug.DebugModuleKey
import freechips.rocketchip.resources.{DTSModel, DTSTimebase}
import freechips.rocketchip.subsystem.{ExtBus, ExtMem}
import testchipip.serdes.SerialTLKey

case class V80Memory(useHBM: Boolean) {
  val rocketBase = BigInt("80000000", 16)
  val size = BigInt(32) << 30
  val nocBase = if (useHBM) BigInt("4000000000", 16) else BigInt("60000000000", 16)
  val profile = if (useHBM) 3 else 1
}
case object V80MemoryKey extends Field[V80Memory]

class WithV80Memory(useHBM: Boolean) extends Config((site, here, up) => {
  case V80MemoryKey => V80Memory(useHBM)
  case DTSModel => "chipyard,v80"
  case DTSTimebase => BigInt(1000000)
  case SerialTLKey => Nil
  case ExtMem => up(ExtMem, site).map { port =>
    val memory = site(V80MemoryKey)
    port.copy(master = port.master.copy(base = memory.rocketBase,
      size = memory.size, idBits = 4), nMemoryChannels = 1, incohBase = None)
  }
  case ExtBus => None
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

class RocketV80DDRConfig extends Config(new WithV80Memory(false) ++ new WithV80Tweaks ++ new chipyard.RocketConfig)
class RocketV80HBMConfig extends Config(new WithV80Memory(true) ++ new WithV80Tweaks ++ new chipyard.RocketConfig)
