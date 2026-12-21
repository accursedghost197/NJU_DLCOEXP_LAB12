# Run the RV32M and PWM unit tests with standalone xsim invocations.
# Usage: vivado -mode batch -source run_cpu_test.tcl
# Prints PASS rv32im_test on success, then RV32IM_PASS.
set dir [file normalize [file dirname [info script]]]
set work [file join $dir lab12.cpu]
file mkdir $work
cd $work
if {[catch {
    foreach {source top} {audio_rv32im rv32im_test audio_mmio audio_mmio_test} {
        exec xvlog --nolog [file join $dir rtl audio $source.v] [file join $dir sim $top.v] 2>@1
        exec xelab --nolog -debug typical $top -s ${top}_sim 2>@1
        set log [exec xsim --nolog ${top}_sim -runall 2>@1]
        puts $log
        if {[string first "PASS $top" $log] < 0} { error "$top failed" }
    }
} msg]} {
    puts $msg
    error "Audio hardware tests failed"
}
puts "RV32IM_PASS"
