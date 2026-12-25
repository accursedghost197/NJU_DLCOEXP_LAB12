set project_dir [file normalize [file dirname [info script]]]
set project_file [file join $project_dir lab12.xpr]
if {[info exists myos_ddr_build]} {
    open_project [file join $project_dir lab12.ddr lab12.xpr]
    set_property verilog_define MYOS_DDR [get_filesets sources_1]
    set_property verilog_define MYOS_DDR [get_filesets sim_1]
} elseif {[current_project -quiet] eq ""} {
    if {[file exists $project_file]} {
        open_project $project_file
    } else {
        create_project lab12 $project_dir -part xc7a100tcsg324-1
    }
} elseif {[file normalize [get_property DIRECTORY [current_project]]] ne $project_dir || [get_property NAME [current_project]] ne "lab12"} {
    error "Open lab12 or close the current project first"
}
set_property target_language Verilog [current_project]
set sources [glob [file join $project_dir board *.v]]
foreach group {cpu soc keyboard vga net audio} {
    lappend sources {*}[glob [file join $project_dir rtl $group *.v]]
}
foreach image {font.mem dusk.mem reaction_map.mem reaction_tiles.mem mascot.mem mascot1.mem mascot2.mem mascot_map.mem mascot_palette.mem} {
    lappend sources [file join $project_dir rtl vga $image]
}
foreach item {program.mem data.mem audio_program.mem audio_data.mem} {
    lappend sources [file join $project_dir firmware $item]
}
set constraints [list [file join $project_dir lab12.xdc]]
if {[info exists myos_ddr_build]} {
    lappend sources [file join $project_dir ddr video_dma.v]
    lappend constraints [file join $project_dir ddr crossing.xdc]
}
set tests [glob [file join $project_dir sim *.v]]
lappend tests [file join $project_dir sim boot_images.mem]
foreach {fileset paths} [list sources_1 $sources sim_1 $tests constrs_1 $constraints] {
    foreach path $paths {
        set path [file normalize $path]
        if {![file exists $path]} {error "Missing project source: $path"}
        if {![llength [get_files -quiet -of_objects [get_filesets $fileset] $path]]} {
            add_files -fileset $fileset -norecurse $path
        }
    }
}
set_property used_in_synthesis false [get_files -of_objects [get_filesets sim_1] *boot_images.mem]
foreach {fileset top} {sources_1 lab12_top sim_1 lab12_top_test} {
    set_property top $top [get_filesets $fileset]
    set_property top_auto_set false [get_filesets $fileset]
    update_compile_order -fileset $fileset
}
set_property xsim.simulate.runtime 0ns [get_filesets sim_1]
