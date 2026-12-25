# Exercise the VGA/PCM units first, then run real firmware on both CPUs.
set dir [file normalize [file dirname [info script]]]
source [file join $dir create_project.tcl]
set_property top_auto_set false [get_filesets sim_1]
set logfile [file join $dir lab12.sim sim_1 behav xsim simulate.log]
set failed [catch {
    foreach top {visual_test dusk_test audio_top_test} {
        set_property top $top [get_filesets sim_1]
        update_compile_order -fileset sim_1
        launch_simulation
        run all
        close_sim
        set fp [open $logfile]
        set logtext [read $fp]
        close $fp
        if {[string first "PASS $top" $logtext] < 0} {error "$top failed, see $logfile"}
        puts "PASS $top"
    }
} detail]
set_property top lab12_top_test [get_filesets sim_1]
update_compile_order -fileset sim_1
if {$failed} {error $detail}
