set dir [file normalize [file dirname [info script]]]
source [file join $dir create_project.tcl]
launch_simulation
run all
close_sim
set logfile [file join $dir lab12.sim sim_1 behav xsim simulate.log]
set fp [open $logfile]
set logtext [read $fp]
close $fp
if {[string first "PASS lab12_top_test" $logtext] < 0} {error "Terminal test failed; see $logfile"}
