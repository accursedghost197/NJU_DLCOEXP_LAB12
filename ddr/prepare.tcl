set root [file normalize [file join [file dirname [info script]] ..]]
create_project -force lab12 [file join $root lab12.ddr] -part xc7a100tcsg324-1
source [file join $root ddr mig.tcl]
wait_on_run myos_ddr_synth_1
if {[get_property PROGRESS [get_runs myos_ddr_synth_1]] ne "100%"} {error "MIG synthesis failed"}
puts MIG_READY
