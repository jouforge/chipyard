package chipyard.fpga.v80

import gemmini.{DefaultGemminiConfig, GemminiConfigs}
import gemmini.Arithmetic.SIntArithmetic
import org.chipsalliance.cde.config.Config

// Use the native V80 memory bus for both Rocket and the Gemmini DMA.
class WithV80Gemmini extends Config(
  new DefaultGemminiConfig(GemminiConfigs.defaultConfig.copy(dma_buswidth = 64)))
