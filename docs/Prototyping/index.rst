Prototyping Flow
================

Chipyard supports FPGA prototyping for local FPGAs supported by `fpga-shells <https://github.com/sifive/fpga-shells>`__.
This includes popular FPGAs such as the AMD/Xilinx VCU118 and ZCU104, and the Digilent Arty A7-35T/A7-100T, Genesys 2, and Nexys Video boards.
The AMD Alveo V80 target uses the AMD Alveo Management Reference Design (AMR).

.. Note:: Of the development boards covered by ``fpga-shells``, Chipyard supports the AMD/Xilinx VCU118 and ZCU104, and Digilent Arty A7-35T/A7-100T, Genesys 2, and Nexys Video boards. ``fpga-shells`` also provides harnesses for the AMD/Xilinx VC707 and some MicroSemi PolarFire boards.
    However, the available examples demonstrate how a user may implement support for other harnesses provided by fpga-shells.

.. toctree::
   :maxdepth: 2
   :caption: Prototyping Flow:

   General
   VCU118
   V80
   ZCU104
   Arty
   Genesys2
   NexysVideo
