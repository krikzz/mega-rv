# Extract system-clock pin delays, including the bidirectional DQ drivers.
project_open bus-test
create_timing_netlist -model slow
read_sdc
set i 0
foreach_in_collection op [get_available_operating_conditions] {
    set_operating_conditions $op
    update_timing_netlist
    set name [get_operating_conditions_info -display_name $op]
    foreach_in_collection c [get_clocks *] {
        if {[get_clock_info -name $c] eq {pll|auto_generated|pll1|clk[0]}} {
            puts "SRAM $i [get_clock_info -period $c] $name"
        }
    }
    report_datasheet -file sram-$i.rpt
    incr i
}
project_close
