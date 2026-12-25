set root [file normalize [file join [file dirname [info script]] ..]]
set dir [file join $root lab12.ddr]
set myos_ddr_build 1
source [file join $root create_project.tcl]
reset_run synth_1
launch_runs synth_1 -jobs 4
wait_on_run synth_1
if {[get_property PROGRESS [get_runs synth_1]] ne "100%"} {error "SoC synthesis failed"}
launch_runs impl_1 -to_step write_bitstream -jobs 4
wait_on_run impl_1
if {[get_property PROGRESS [get_runs impl_1]] ne "100%"} {error "DDR implementation failed"}
open_run impl_1
report_cdc -details -file [file join $dir ddr_cdc.rpt]
check_timing -verbose -file [file join $dir ddr_check.rpt]
report_clock_interaction -file [file join $dir ddr_clock_interaction.rpt]
foreach type {max min} {
    set slack [get_property SLACK [get_timing_paths -delay_type $type -max_paths 1]]
    puts "DDR_TIMING $type $slack ns"
    if {$slack eq "" || $slack<0} {error "Timing failed: $type"}
}
file copy -force [file join $dir lab12.runs impl_1 lab12_top.bit] [file join $root build lab12_ddr.bit]
puts DDR_BITSTREAM_PASS
