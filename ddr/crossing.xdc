# Epoch toggles cross at the first synchronizer only. Address/length are
# held from request to ACK and sampled after three UI clocks. Constrain
# these bundled paths to less than a single 81.25 MHz UI cycle.
set_false_path -to [get_pins -hierarchical -regexp {.*dma/(wr_sync|rd_sync|calibrated|write_done|read_done|bus_error)_reg\[0\]/D}]
set_max_delay -datapath_only 11.0 -from [get_cells -hierarchical -regexp {.*dma/(write_slot|read_base|read_bank|read_full)_reg.*}] -to [get_cells -hierarchical -regexp {.*dma/(awaddr|araddr|arlen|bank)_reg.*}]
# Dual-clock distributed overlay RAM: UI writes the opposite line bank.
# The last beat precedes rack, two pixel-clock sync stages and the next
# row's x=384 display window. Bound write propagation to one UI period.
# This applies only to RAM write clock -> data, never the read address.
set_max_delay -datapath_only 11.0 -from [get_pins -hierarchical -regexp {.*dma/sprites_reg.*/CLK}] -to [get_pins -hierarchical -regexp {.*dma/sprite_d_reg\[[0-9]+\]/D}]
