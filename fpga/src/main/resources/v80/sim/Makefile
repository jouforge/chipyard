SIM = verilator
TOPLEVEL_LANG = verilog
TOPLEVEL = v80_soc
MODULE = test_v80
V80_SRC := $(abspath ..)
VERILOG_SOURCES := $(V80_SRC)/v80_soc.v
COMPILE_ARGS += -F $(FILELIST) -Wno-fatal -DPRINTF_COND=0
SIM_BUILD := $(dir $(FILELIST))v80_sim
COCOTB_RESULTS_FILE := $(SIM_BUILD)/results.xml
export PYTHONPATH := $(CURDIR):$(PYTHONPATH)
export V80_PAYLOAD := $(V80_SRC)/software/build/v80-bare.bin
export V80_BANK_PROBE := $(V80_SRC)/software/build/v80-banks.bin
include $(shell cocotb-config --makefiles)/Makefile.sim

.PHONY: check
check: sim
	python3 -c 'import sys, xml.etree.ElementTree as ET; t = ET.parse("$(COCOTB_RESULTS_FILE)"); sys.exit(not t.findall(".//testcase") or bool(t.findall(".//failure") + t.findall(".//error")))'
