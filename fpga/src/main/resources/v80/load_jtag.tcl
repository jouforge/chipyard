# Load an AMC boot image and its matching PL into one V80 through JTAG.
# The PCIe host must detach the card's functions before invoking this script.
if {$argc != 4} {error "usage: load_jtag.tcl hw_server exact_hw_target amr_ospi.bin application_pld.pdi"}
lassign $argv server target boot pl
set boot [file normalize $boot]
set pl [file normalize $pl]
set bootgen [file join $::env(XILINX_VIVADO) bin bootgen]
set pl_header [exec $bootgen -arch versal -read $pl ih]
if {![regexp -nocase {parent_unique_id[^:]*:\s*(0x[[:xdigit:]]+)} $pl_header -> parent] || $parent == 0} {
    error "Cannot identify the parent of $pl"
}
set boot_header [exec $bootgen -arch versal -read $boot ih]
set matched false
foreach {line id} [regexp -all -inline -nocase \
        {id \(0x18\)\s*:\s*0x18700000\s+unique_id \(0x24\)\s*:\s*(0x[[:xdigit:]]+)} $boot_header] {
    if {$id == $parent} {set matched true}
}
if {!$matched} {error "AMC boot image does not contain the PL parent $parent"}

open_hw_manager
connect_hw_server -url $server
if {[lsearch -exact [get_hw_targets -quiet] $target] < 0} {error "Cannot find V80 cable $target"}
current_hw_target $target
open_hw_target $target
set device [get_hw_devices -quiet -filter {PART == xcv80}]
if {[llength $device] != 1} {error "Expected one V80 on $target, found $device"}
current_hw_device $device
set_property PROGRAM.FILE $boot $device
program_hw_devices $device
set_property PROGRAM.FILE $pl $device
program_hw_devices -skip_reset $device
close_hw_target $target
disconnect_hw_server
close_hw_manager
