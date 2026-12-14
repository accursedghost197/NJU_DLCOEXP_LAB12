set dir [file normalize [file dirname [info script]]]
source [file join $dir create_project.tcl]
set boot_only [expr {[lsearch -exact $argv boot]>=0}]
set_property generic BOOT_ONLY=$boot_only [get_filesets sim_1]
set failed [catch {launch_simulation} detail]
set_property generic {} [get_filesets sim_1]
if {$failed} {error $detail}
run all
close_sim
set logfile [file join $dir lab12.sim sim_1 behav xsim simulate.log]
set fp [open $logfile]
set logtext [read $fp]
close $fp
if {[string first "PASS lab12_top_test" $logtext] < 0} {error "Terminal test failed; see $logfile"}
