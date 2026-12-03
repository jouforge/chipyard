#########################################################################################
# fpga prototype makefile
#########################################################################################

#########################################################################################
# general path variables
#########################################################################################
base_dir=$(abspath ..)
sim_dir=$(abspath .)

# do not generate simulation files
sim_name := none

#########################################################################################
# include shared variables
#########################################################################################
SUB_PROJECT ?= vcu118

ifeq ($(SUB_PROJECT),v80)
	SBT_PROJECT       ?= chipyard_fpga
	MODEL             ?= V80FPGATestHarness
	VLOG_MODEL        ?= $(MODEL)
	MODEL_PACKAGE     ?= chipyard.fpga.v80
	CONFIG            ?= RocketV80Config
	CONFIG_PACKAGE    ?= chipyard.fpga.v80
	GENERATOR_PACKAGE ?= chipyard
	TB                ?= none
	TOP               ?= ChipTop
	BOARD             ?= v80
	FPGA_BRAND        ?= xilinx
endif

ifeq ($(SUB_PROJECT),vc707)
	SBT_PROJECT       ?= chipyard_fpga
	MODEL             ?= VC707FPGATestHarness
	VLOG_MODEL        ?= VC707FPGATestHarness
	MODEL_PACKAGE     ?= chipyard.fpga.vc707
	CONFIG            ?= RocketVC707Config
	CONFIG_PACKAGE    ?= chipyard.fpga.vc707
	GENERATOR_PACKAGE ?= chipyard
	TB                ?= none # unused
	TOP               ?= ChipTop
	BOARD             ?= vc707
	FPGA_BRAND        ?= xilinx
endif

ifeq ($(SUB_PROJECT),vcu118)
	SBT_PROJECT       ?= chipyard_fpga
	MODEL             ?= VCU118FPGATestHarness
	VLOG_MODEL        ?= VCU118FPGATestHarness
	MODEL_PACKAGE     ?= chipyard.fpga.vcu118
	CONFIG            ?= RocketVCU118Config
	CONFIG_PACKAGE    ?= chipyard.fpga.vcu118
	GENERATOR_PACKAGE ?= chipyard
	TB                ?= none # unused
	TOP               ?= ChipTop
	BOARD             ?= vcu118
	FPGA_BRAND        ?= xilinx
endif

ifeq ($(SUB_PROJECT),zcu104)
	SBT_PROJECT       ?= chipyard_fpga
	MODEL             ?= ZCU104FPGATestHarness
	VLOG_MODEL        ?= ZCU104FPGATestHarness
	MODEL_PACKAGE     ?= chipyard.fpga.zcu104
	CONFIG            ?= RocketZCU104Config
	CONFIG_PACKAGE    ?= chipyard.fpga.zcu104
	GENERATOR_PACKAGE ?= chipyard
	TB                ?= none # unused
	TOP               ?= ChipTop
	BOARD             ?= zcu104
	FPGA_BRAND        ?= xilinx
endif

ifeq ($(SUB_PROJECT),genesys2)
	SBT_PROJECT       ?= chipyard_fpga
	MODEL             ?= Genesys2Harness
	VLOG_MODEL        ?= Genesys2Harness
	MODEL_PACKAGE     ?= chipyard.fpga.genesys2
	CONFIG            ?= RocketGenesys2Config
	CONFIG_PACKAGE    ?= chipyard.fpga.genesys2
	GENERATOR_PACKAGE ?= chipyard
	TB                ?= none # unused
	TOP               ?= ChipTop
	BOARD             ?= genesys2
	FPGA_BRAND        ?= xilinx
endif

ifeq ($(SUB_PROJECT),nexysvideo)
	SBT_PROJECT       ?= chipyard_fpga
	MODEL             ?= NexysVideoHarness
	VLOG_MODEL        ?= NexysVideoHarness
	MODEL_PACKAGE     ?= chipyard.fpga.nexysvideo
	CONFIG            ?= RocketNexysVideoConfig
	CONFIG_PACKAGE    ?= chipyard.fpga.nexysvideo
	GENERATOR_PACKAGE ?= chipyard
	TB                ?= none # unused
	TOP               ?= ChipTop
	BOARD             ?= nexys_video
	FPGA_BRAND        ?= xilinx
endif

ifeq ($(SUB_PROJECT),arty35t)
	# TODO: Fix with Arty
	SBT_PROJECT       ?= chipyard_fpga
	MODEL             ?= Arty35THarness
	VLOG_MODEL        ?= Arty35THarness
	MODEL_PACKAGE     ?= chipyard.fpga.arty
	CONFIG            ?= TinyRocketArtyConfig
	CONFIG_PACKAGE    ?= chipyard.fpga.arty
	GENERATOR_PACKAGE ?= chipyard
	TB                ?= none # unused
	TOP               ?= ChipTop
	BOARD             ?= arty
	FPGA_BRAND        ?= xilinx
endif
ifeq ($(SUB_PROJECT),arty100t)
	# TODO: Fix with Arty
	SBT_PROJECT       ?= chipyard_fpga
	MODEL             ?= Arty100THarness
	VLOG_MODEL        ?= Arty100THarness
	MODEL_PACKAGE     ?= chipyard.fpga.arty100t
	CONFIG            ?= RocketArty100TConfig
	CONFIG_PACKAGE    ?= chipyard.fpga.arty100t
	GENERATOR_PACKAGE ?= chipyard
	TB                ?= none # unused
	TOP               ?= ChipTop
	BOARD             ?= arty_a7_100
	FPGA_BRAND        ?= xilinx
endif
ifeq ($(SUB_PROJECT),datastorm)
	SBT_PROJECT       ?= chipyard_fpga
	MODEL             ?= DatastormHarness
	VLOG_MODEL        ?= DatastormHarness
	MODEL_PACKAGE     ?= chipyard.fpga.datastorm
	CONFIG            ?= RocketDatastormConfig
	CONFIG_PACKAGE    ?= chipyard.fpga.datastorm
	GENERATOR_PACKAGE ?= chipyard
	TB                ?= none # unused
	TOP               ?= ChipTop
	BOARD			  ?= trenz_datastorm
	FPGA_BRAND        ?= altera
endif

export USE_CHISEL6=1

include $(base_dir)/variables.mk

# default variables to build the arty example
# setup the board to use

.PHONY: default
default: $(mcs)

#########################################################################################
# misc. directories
#########################################################################################
fpga_dir := $(base_dir)/fpga/fpga-shells/$(FPGA_BRAND)
fpga_common_script_dir := $(fpga_dir)/common/tcl

#########################################################################################
# setup misc. sim files
#########################################################################################
# copy files but ignore *.h files in *.f (match vcs)
$(sim_files): $(SIM_FILE_REQS) $(ALL_MODS_FILELIST) | $(GEN_COLLATERAL_DIR)
	-cp -f $(SIM_FILE_REQS) $(GEN_COLLATERAL_DIR)
	touch $@
	$(foreach file,\
		$(SIM_FILE_REQS),\
		$(if $(filter %.h,$(file)),\
			,\
			echo "$(addprefix $(GEN_COLLATERAL_DIR)/, $(notdir $(file)))" >> $@;))

#########################################################################################
# import other necessary rules and variables
#########################################################################################
include $(base_dir)/common.mk

#########################################################################################
# copy from other directory
#########################################################################################
all_vsrcs := \
	$(base_dir)/generators/rocket-chip-blocks/vsrc/SRLatch.v

#########################################################################################
# vivado rules
#########################################################################################
# combine all sources into single .f
synth_list_f := $(build_dir)/$(long_name).vsrcs.f
$(synth_list_f): $(sim_common_files) $(all_vsrcs)
	rm -f $@
	$(foreach file,$(all_vsrcs),echo "$(file)" >> $@;)
	cat $(sim_common_files) >> $@

ifeq ($(FPGA_BRAND),xilinx)
ifeq ($(BOARD),v80)
v80_src := $(sim_dir)/src/main/resources/v80
AMR_V80_BASE ?= $(sim_dir)/amr_vivado_designs/alveo_v80/platforms/v80_base
AMR_ROOT ?= $(sim_dir)/amr
VIVADO ?= vivado
V80_JOBS ?= 8
V80_DIMM ?= 1
ifneq ($(V80_DIMM),1)
ifneq ($(V80_DIMM),0)
$(error V80_DIMM must be 0 or 1)
endif
endif
v80_run_dir := $(build_dir)$(if $(filter 0,$(V80_DIMM)),/no-dimm)
v80_platform := $(abspath $(AMR_V80_BASE))
v80_reference := $(abspath $(if $(filter 0,$(V80_DIMM)),$(AMR_NO_DIMM_DCP),$(AMR_INITIAL_DCP)))
# The three stock names carry an independent expected ID for the RTL smoke test.
v80_profile_RocketV80DDRConfig := 1
v80_profile_RocketV80Config := 2
v80_profile_RocketV80HBMConfig := 3
V80_EXPECT_PROFILE ?= $(v80_profile_$(CONFIG))
.PHONY: v80-smoke v80-jtag-smoke
v80-jtag-smoke: v80_test_args := MODULE=test_debug COCOTB_RESULTS_FILE="$(build_dir)/v80_sim/debug.xml"
v80-smoke v80-jtag-smoke: $(sim_common_files)
	$(MAKE) -C $(v80_src)/software bare bank-probe
	V80_EXPECT_PROFILE=$(V80_EXPECT_PROFILE) $(MAKE) -C $(v80_src)/sim FILELIST="$(sim_common_files)" $(v80_test_args) check

v80_boot_model := $(build_dir)/v80_boot/Vv80_soc
v80_mm := $(base_dir)/generators/testchipip/src/main/resources/testchipip/csrc
$(v80_boot_model): $(sim_common_files) $(v80_src)/sim/boot.cc $(v80_src)/v80_soc.v $(v80_mm)/mm.cc $(v80_mm)/mm.h
	verilator --cc --exe --build -j $(V80_JOBS) -Wno-fatal -DPRINTF_COND=0 --top-module v80_soc \
		--Mdir "$(@D)" -CFLAGS "-I$(v80_mm) -I$(RISCV)/include" \
		-F "$(sim_common_files)" "$(v80_src)/v80_soc.v" "$(v80_src)/sim/boot.cc" "$(v80_mm)/mm.cc"
.PHONY: v80-linux-smoke
v80-linux-smoke: $(v80_boot_model)
	test -r "$(V80_LINUX_PAYLOAD)"
	$(v80_boot_model) linux "$(V80_LINUX_PAYLOAD)"

BIT_FILE := $(v80_run_dir)/obj/$(MODEL)_pld.pdi
v80_amr_inputs := $(wildcard $(addprefix $(v80_platform)/,scripts/config_bd.tcl xdc/impl.xdc xdc/impl.pins.xdc ip/*/component.xml))
ifneq ($(v80_reference),)
v80_ref_run := $(dir $(v80_reference))
v80_amr_inputs += $(v80_ref_run)v80_base_wrapper.ncr $(v80_ref_run)../../v80_base.gen/sources_1/bd/v80_base/nsln/v80_base.ncr
endif
.PHONY: v80-build-inputs
$(v80_run_dir)/amr-inputs: v80-build-inputs
	@mkdir -p "$(@D)"
	@test -r "$(v80_platform)/scripts/config_bd.tcl" || { \
		echo "Missing V80 board design at $(v80_platform). Initialize fpga/amr_vivado_designs or set AMR_V80_BASE." >&2; exit 1; }
	@{ printf '%s\n' "$(v80_platform)" "$(v80_reference)" "$(VIVADO)"; git -C "$(v80_platform)" rev-parse HEAD 2>/dev/null || true; } > "$@.tmp"
	@cmp -s "$@.tmp" "$@" && rm "$@.tmp" || mv "$@.tmp" "$@"

$(BIT_FILE): $(synth_list_f) $(v80_run_dir)/amr-inputs $(v80_amr_inputs) $(v80_reference) $(addprefix $(v80_src)/,build.tcl implement.tcl v80_soc.v lock_noc.py noc_effort.tcl jtag.xdc)
	cd $(v80_run_dir) && $(VIVADO) -mode batch -source $(v80_src)/build.tcl \
		-tclargs "$(v80_platform)" "$(synth_list_f)" "$(build_dir)/$(long_name).v80.tcl" \
		"$(v80_src)" "$@" "$(V80_JOBS)" "$(V80_DIMM)" "$(v80_reference)"
	test -s "$@"
.PHONY: v80-amr-boot
v80-amr-boot: $(BIT_FILE)
	@test -x "$(AMR_ROOT)/fw/AMC/scripts/build.sh" || { \
		echo "Missing AMC firmware builder at $(AMR_ROOT). Initialize fpga/amr or set AMR_ROOT." >&2; exit 1; }
	mkdir -p "$(v80_run_dir)/firmware"
	cd "$(v80_run_dir)/firmware" && "$(abspath $(AMR_ROOT))/fw/AMC/scripts/build.sh" \
		-profile v80 -xsa "$(v80_run_dir)/obj/v80_base.xsa"
	test -s "$(v80_run_dir)/firmware/build_amc/amr_ospi_fpt.bin"
else
BIT_FILE := $(build_dir)/obj/$(MODEL).bit
$(BIT_FILE): $(synth_list_f)
	cd $(build_dir); vivado \
		-nojournal -mode batch \
		-source $(fpga_common_script_dir)/vivado.tcl \
		-tclargs \
			-top-module "$(MODEL)" \
			-F "$(synth_list_f)" \
			-board "$(BOARD)" \
			-ip-vivado-tcls "$(shell find '$(build_dir)' -name '*.vivado.tcl')"
endif
endif
ifeq ($(FPGA_BRAND),altera)
BIT_FILE := $(build_dir)/output_files/$(MODEL).qsf
$(BIT_FILE): $(synth_list_f)
	cd $(build_dir); quartus_sh \
		-t $(fpga_common_script_dir)/quartus.tcl \
		"$(MODEL)" \
		"$(BOARD)" \
		"$(long_name)" \
		"$(shell find '$(build_dir)' -name '*.quartus.tcl')"
endif

.PHONY: bitstream
bitstream: $(BIT_FILE)

.PHONY: debug-bitstream
debug-bitstream: $(build_dir)/obj/post_synth.dcp
	cd $(build_dir); vivado \
		-nojournal -mode batch \
		-source $(sim_dir)/scripts/run_impl_bitstream.tcl \
		-tclargs \
			$(build_dir)/obj/post_synth.dcp \
			$(BOARD) \
			$(build_dir)/debug_obj \
			$(fpga_common_script_dir)

#########################################################################################
# general cleanup rules
#########################################################################################
.PHONY: clean
clean:
	rm -rf $(gen_dir)
