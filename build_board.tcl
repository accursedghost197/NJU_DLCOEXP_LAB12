set dir [file normalize [file dirname [info script]]]
source [file join $dir create_project.tcl]
reset_run synth_1
launch_runs synth_1 -jobs 4
wait_on_run synth_1
if {[get_property PROGRESS [get_runs synth_1]] ne "100%"} {error "Synthesis failed"}
launch_runs impl_1 -to_step write_bitstream -jobs 4
wait_on_run impl_1
if {[get_property PROGRESS [get_runs impl_1]] ne "100%"} {error "Implementation failed"}
open_run impl_1
report_cdc -file [file join $dir lab12.runs impl_1 lab12_cdc.rpt]
check_timing -verbose -file [file join $dir lab12.runs impl_1 lab12_check_timing.rpt]
foreach type {max min} {
    set path [get_timing_paths -delay_type $type -max_paths 1]
    if {![llength $path] || [get_property SLACK $path] < 0} {error "Timing failed: $type"}
    puts "LAB12_TIMING $type [get_property SLACK $path] ns"
}
file mkdir [file join $dir build]
file copy -force [file join $dir lab12.runs impl_1 lab12_top.bit] [file join $dir build lab12_top.bit]
puts "LAB12_BITSTREAM_PASS"
