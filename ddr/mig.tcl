# Run in a separate project so the BRAM-only project remains portable.
set presets [glob -nocomplain [file join $::env(XILINX_VIVADO) data boards board_files nexys-a7-100t * * mig.prj]]
if {![llength $presets]} {error "Install the Digilent Nexys A7-100T board preset for Vivado"}
set source_xml [lindex [lsort -dictionary $presets] end]
set fp [open $source_xml]
set xml [read $fp]
close $fp
# Share the 100 MHz clock input with the existing SoC.
set xml [string map [list {<SystemClock>Single-Ended</SystemClock>} {<SystemClock>No Buffer</SystemClock>} design_1_mig_7series_0_0 myos_ddr] $xml]
set gen [get_property DIRECTORY [current_project]]
set prj [file join $gen mig.prj]
set fp [open $prj w]
puts $fp $xml
close $fp
create_ip -name mig_7series -vendor xilinx.com -library ip -version 4.2 -module_name myos_ddr
set_property CONFIG.XML_INPUT_FILE $prj [get_ips myos_ddr]
generate_target all [get_ips myos_ddr]
create_ip_run [get_ips myos_ddr]
launch_runs myos_ddr_synth_1 -jobs 2
