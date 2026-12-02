# Finish the segmented AMR implementation and publish checked artifacts.
if {$reference ne ""} {
    set reference [file normalize $reference]
    set ref_run [file dirname $reference]
    set ref_project [file dirname [file dirname $ref_run]]
    set ref_bd $ref_project/v80_base.gen/sources_1/bd/v80_base/nsln/v80_base.ncr
    exec python3 $resources/lock_noc.py $ref_run/v80_base_wrapper.ncr $ref_bd v80_project/static.ncr
    launch_runs synth_1 -jobs $jobs
    wait_on_run synth_1
    if {[get_property PROGRESS [get_runs synth_1]] ne "100%"} {error "V80 synthesis failed"}
    open_bd_design $bd
    set_param noc.enableCompilerHiEffort true
    read_noc_solution v80_project/static.ncr
    write_noc_solution -force v80_project/locked.ncr
    puts [exec python3 $resources/lock_noc.py $ref_run/v80_base_wrapper.ncr v80_project/locked.ncr]
    file copy -force v80_project/locked.ncr v80_project/v80_base.gen/sources_1/bd/v80_base/nsln/v80_base.ncr
    set_property STEPS.INIT_DESIGN.TCL.PRE $resources/noc_effort.tcl [get_runs impl_1]
    set_property STEPS.PLACE_DESIGN.ARGS.NO_NOC_OPT true [get_runs impl_1]
}
launch_runs impl_1 -to_step write_device_image -jobs $jobs
wait_on_run impl_1
if {[get_property PROGRESS [get_runs impl_1]] ne "100%"} {error "V80 implementation failed"}
open_run impl_1
set reports [file join [file dirname $image] reports]
file mkdir $reports
report_timing_summary -report_unconstrained -file $reports/timing.rpt
report_route_status -file $reports/route.rpt
report_cdc -details -file $reports/cdc.rpt
report_drc -file $reports/drc.rpt
report_utilization -hierarchical -file $reports/utilization.rpt
set clock_report [check_timing -override_defaults no_clock -return_string]
if {![regexp {checking no_clock \(0\)} $clock_report]} {error "Unclocked V80 endpoints: $clock_report"}
if {![report_route_status -boolean_check ROUTED_FULLY] || [report_route_status -boolean_check ERRORS_IN_ROUTES]} {
    error "Incomplete V80 routing"
}
foreach delay {min max} {
    set path [get_timing_paths -delay_type $delay -max_paths 1]
    if {$path eq "" || [get_property SLACK $path] < 0} {error "V80 $delay timing failed"}
}
if {[llength [get_drc_violations -quiet -filter {SEVERITY == "Error" || SEVERITY == "Critical Warning"}]]} {
    error "Unresolved V80 DRC violations"
}
set impl [get_property DIRECTORY [get_runs impl_1]]
write_hw_platform -fixed -force [file join [file dirname $image] v80_base.xsa]
set bootgen [file join $::env(XILINX_VIVADO) bin bootgen]
proc pdi_header {bootgen image report} {
    set header [exec $bootgen -arch versal -read $image ih]
    set fd [open $report w]
    puts $fd $header
    close $fd
    if {![regexp -nocase {parent_unique_id[^:]*:\s*(0x[[:xdigit:]]+)} $header -> parent]} {
        error "Cannot read PL parent ID from $image"
    }
    return $parent
}
set pl $impl/${proj_name}_wrapper_pld.pdi
set parent [pdi_header $bootgen $pl $reports/pl-header.txt]
if {$reference ne ""} {
    puts [exec python3 $resources/lock_noc.py $ref_run/v80_base_wrapper.ncr $impl/${proj_name}_wrapper.ncr]
    pr_verify -initial $reference -additional $impl/${proj_name}_wrapper_routed.dcp \
        -file $reports/amr-compatibility.rpt
    set initial_pl $ref_run/${proj_name}_wrapper_pld.pdi
    if {[file isfile $initial_pl] && $parent ne [pdi_header $bootgen $initial_pl $reports/reference-header.txt]} {
        error "PL parent ID differs from the reference AMR image"
    }
} else {
    file delete -force $reports/amr-compatibility.rpt $reports/reference-header.txt
}
file copy -force $impl/${proj_name}_wrapper_boot.pdi [file join [file dirname $image] ${proj_name}_wrapper_boot.pdi]
file copy -force $pl $image.tmp
file rename -force $image.tmp $image
