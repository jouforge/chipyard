# Build the application in the AMD V80 segmented configuration project.
lassign $argv platform filelist config resources image jobs dimm reference
set platform [file normalize $platform]
set resources [file normalize $resources]
set image [file normalize $image]
set proj_name v80_base
source $config
if {$dimm ni {0 1} || (!$dimm && (!$system_hbm || !$data_hbm))} {
    error "V80_DIMM=0 requires HBM for both system RAM and compute memory"
}
create_project -force $proj_name v80_project -part xcv80-lsva4737-2MHP-e-S
if {[info exists ::env(V80_IP_CACHE)] && $::env(V80_IP_CACHE) ne ""} {
    config_ip_cache -use_cache_location [file normalize $::env(V80_IP_CACHE)]
}
set_property board_part xilinx.com:v80:part0:2.0 [current_project]
set_property segmented_configuration true [current_project]
set_property ip_repo_paths [list $platform/ip] [current_project]
update_ip_catalog

# The AMD 2026.1 V80 source uses scalar port names for these four
# differential pins. Board part 2.0 emits one-bit vectors with P/N reversed.
set fd [open $platform/xdc/impl.pins.xdc]
set pins [read $fd]
close $fd
foreach {port old new} {
    hbm_ref_clk_0_clk_p N18 N19
    hbm_ref_clk_0_clk_n N19 N18
    hbm_ref_clk_1_clk_p N38 N37
    hbm_ref_clk_1_clk_n N37 N38
} {
    set pattern [format {PACKAGE_PIN %s( +\} \[get_ports )"%s"\]} $old $port]
    if {[regsub -all $pattern $pins [format {PACKAGE_PIN %s\1{%s[0]}]} $new $port] pins] != 1} {
        error "Unexpected AMR HBM clock constraint for $port"
    }
}
if {!$dimm} {
    set pins [join [lsearch -all -inline -not -regexp [split $pins "\n"] \
        {get_ports "(CH0_DDR4_0_1_|sys_clk0_1_)}] "\n"]
}
set fd [open v80_project/v80.pins.xdc w]
puts -nonewline $fd $pins
close $fd
# The AMR source also ships placements and reset exceptions for a
# top_i/base_logic shell. Its v80_base_wrapper uses the v80_base_i hierarchy.
# Retain the device floorplan and apply only constraints for this hierarchy.
set fd [open $platform/xdc/impl.xdc]
set floorplan [split [read $fd] "\n"]
close $fd
set fd [open v80_project/v80.impl.xdc w]
foreach line $floorplan {
    if {![regexp {top_i/(base_logic|clock_reset)} $line]} {puts $fd $line}
}
close $fd
add_files -fileset constrs_1 [list v80_project/v80.impl.xdc v80_project/v80.pins.xdc $resources/jtag.xdc]
set_property used_in_synthesis false [get_files -of_objects [get_filesets constrs_1]]
set_property PROCESSING_ORDER LATE [get_files jtag.xdc]
set fd [open $filelist]
set incdirs {}
set sources {}
foreach path [split [read $fd] "\n"] {
    set path [string trim $path]
    if {$path eq ""} continue
    if {[file extension $path] in {.v .sv .vh .svh}} {
        lappend sources $path
        lappend incdirs [file dirname $path]
    }
}
close $fd
add_files -norecurse $sources
set_property include_dirs [lsort -unique $incdirs] [current_fileset]
add_files -norecurse $resources/v80_soc.v
source $platform/scripts/config_bd.tcl
set noc [get_bd_cells axi_noc_cips]
if {!$dimm} {
    # Remove the socketed DIMM and its boot-time calibration. The other
    # controller serves the soldered board memory used by AMR management.
    foreach port [get_bd_intf_pins $noc/S*_AXI] {
        set targets [get_property CONFIG.CONNECTIONS $port]
        set_property CONFIG.CONNECTIONS [dict remove $targets M02_INI M03_INI] $port
    }
    foreach pin {M02_INI M03_INI} {
        delete_bd_objs [get_bd_intf_nets -of_objects [get_bd_intf_pins $noc/$pin]]
    }
    delete_bd_objs [get_bd_cells axi_noc_mc_ddr4_1]
    delete_bd_objs [get_bd_intf_ports {CH0_DDR4_0_1 sys_clk0_1}]
    set_property CONFIG.NUM_NMI 2 $noc
}

proc ip {type name} {create_bd_cell -type ip -vlnv xilinx.com:ip:$type:* $name}
proc wire {args} {
    set pins {}
    foreach name $args {lappend pins [get_bd_pins $name]}
    connect_bd_net {*}$pins
}
proc bus {a b} {connect_bd_intf_net [get_bd_intf_pins $a] [get_bd_intf_pins $b]}
proc map_range {master target address size} {
    assign_bd_address -target_address_space [get_bd_addr_spaces $master] \
        -offset $address -range $size [get_bd_addr_segs $target]
}

create_bd_cell -type module -reference v80_soc soc
ip clk_wizard cpu_clock
set_property -dict [list CONFIG.PRIM_SOURCE No_buffer CONFIG.USE_RESET false \
    CONFIG.CLKOUT_REQUESTED_OUT_FREQUENCY "$clock_mhz,100,100,100,100,100,100" \
    CONFIG.USE_LOCKED true] [get_bd_cells cpu_clock]
wire cips/pl2_ref_clk cpu_clock/clk_in1
ip proc_sys_reset cpu_reset
wire cips/pl0_resetn cpu_reset/ext_reset_in
wire cpu_clock/locked cpu_reset/dcm_locked
wire cpu_clock/clk_out1 cpu_reset/slowest_sync_clk soc/clk
wire cpu_reset/peripheral_aresetn soc/aresetn

# Keep AMR's GPIO at its original BAR2 offset and clock. A second clock on
# SmartConnect crosses from AMR's PCIe clock to the Rocket clock.
current_bd_instance /PF1
set_property -dict {CONFIG.NUM_MI 3 CONFIG.NUM_CLKS 2} [get_bd_cells smartconnect_pf1]
create_bd_pin -dir I -type clk user_clk
wire user_clk smartconnect_pf1/aclk1
foreach {port output} {M_CONTROL M01_AXI M_CONSOLE M02_AXI} {
    create_bd_intf_pin -mode Master -vlnv xilinx.com:interface:aximm_rtl:1.0 $port
    bus smartconnect_pf1/$output $port
}
current_bd_instance /
ip axi_gpio control
set_property -dict {CONFIG.C_GPIO_WIDTH 4 CONFIG.C_ALL_OUTPUTS 1 CONFIG.C_DOUT_DEFAULT 0x00000000
    CONFIG.C_IS_DUAL 1 CONFIG.C_GPIO2_WIDTH 32 CONFIG.C_ALL_INPUTS_2 1} [get_bd_cells control]
ip axi_uartlite console
set_property -dict {CONFIG.C_BAUDRATE 115200 CONFIG.C_DATA_BITS 8 CONFIG.C_USE_PARITY 0} [get_bd_cells console]
wire cpu_clock/clk_out1 PF1/user_clk control/s_axi_aclk console/s_axi_aclk
wire cpu_reset/peripheral_aresetn control/s_axi_aresetn console/s_axi_aresetn
wire control/gpio_io_o soc/control
wire soc/status control/gpio2_io_i
wire soc/uart_tx console/rx
wire console/tx soc/uart_rx
bus PF1/M_CONTROL control/S_AXI
bus PF1/M_CONSOLE console/S_AXI
map_range cips/CPM_PCIE_NOC_1 control/S_AXI/Reg 0x20200100000 4K
map_range cips/CPM_PCIE_NOC_1 console/S_AXI/Reg 0x20200110000 64K

foreach space [get_bd_addr_spaces cips/FPD_CCI_NOC_*] {
    foreach seg {control/S_AXI/Reg console/S_AXI/Reg} {
        exclude_bd_addr_seg -target_address_space $space [get_bd_addr_segs $seg]
    }
}

# The BLI initiators can reach both HBM and the DIMM's second DDRMC port.
# Keep the AMR boot-time traffic and its destination IDs intact. When both
# Rocket masters use the DIMM, SmartConnect arbitrates one physical port.
if {$data_hbm} {
    set pins {HBM00_AXI HBM01_AXI}
    set masters {soc/M_MEM soc/M_DATA}
    set data_targets {}
    foreach pc $data_hbm_pcs {
        lappend data_targets [format "HBM%d_PORT%d" [expr {$pc / 2}] [expr {2 * ($pc % 2)}]]
    }
    set targets [list [expr {$system_hbm ? "HBM0_PORT0" : "M03_INI"}] $data_targets]
} else {
    ip smartconnect memory_mux
    set_property -dict {CONFIG.NUM_SI 2 CONFIG.NUM_MI 1} [get_bd_cells memory_mux]
    wire cpu_clock/clk_out1 memory_mux/aclk
    wire cpu_reset/peripheral_aresetn memory_mux/aresetn
    bus soc/M_MEM memory_mux/S00_AXI
    bus soc/M_DATA memory_mux/S01_AXI
    set pins {HBM00_AXI}
    set masters {memory_mux/M00_AXI}
    set targets {M03_INI}
}
set_property -dict [list CONFIG.NUM_HBM_BLI [llength $pins] CONFIG.NUM_CLKS 10] $noc
if {$data_hbm && !$system_hbm} {
    # Reuse the two-bank DDR/HBM placement. With all 32 PCs reachable,
    # unconstrained NMUs can conflict with the static AMR destination IDs.
    set_property CONFIG.PHYSICAL_LOC NOC_NMU_HBM2E_X11Y0 [get_bd_intf_pins $noc/HBM00_AXI]
    set_property CONFIG.PHYSICAL_LOC NOC_NMU_HBM2E_X7Y0 [get_bd_intf_pins $noc/HBM01_AXI]
}
set_property CONFIG.ASSOCIATED_BUSIF [join $pins :] [get_bd_pins $noc/aclk9]
wire cpu_clock/clk_out1 $noc/aclk9
foreach master $masters pin $pins endpoints $targets {
    set paths {}
    foreach endpoint $endpoints {
        lappend paths $endpoint {read_bw {100} write_bw {100} initial_boot {false}}
    }
    set_property CONFIG.CONNECTIONS $paths [get_bd_intf_pins $noc/$pin]
    bus $master $noc/$pin
}
foreach {src hbm} [list soc/M_MEM $system_hbm soc/M_DATA $data_hbm] {
    if {!$hbm} {
        map_range $src axi_noc_mc_ddr4_1/S01_INI/C1_DDR_CH2 0x60000000000 32G
    } elseif {$src eq "soc/M_MEM"} {
        map_range $src $noc/HBM00_AXI/HBM0_PC0 0x4000000000 1G
    } else {
        foreach pc $data_hbm_pcs {
            set seg [format "%s/HBM01_AXI/HBM%d_PC%d" $noc [expr {$pc / 2}] [expr {$pc % 2}]]
            map_range $src $seg [format "0x%X" [expr {0x4000000000 + ($pc << 30)}]] 1G
        }
    }
}
validate_bd_design
save_bd_design
set bd [get_files $proj_name.bd]
add_files -norecurse [make_wrapper -files $bd -top]
set_property top ${proj_name}_wrapper [current_fileset]
update_compile_order -fileset sources_1
source $resources/implement.tcl
