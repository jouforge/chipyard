# AXI GPIO changes TCK on a rising edge of its AXI clock. Even consecutive
# writes need two rising edges for a full JTAG cycle. AXI GPIO numbers its
# output registers in descending order. Software bit 1 is physical bit 2.
set v80_tck_reg [get_cells -hier -regexp {^.*/control/.*gpio_Data_Out_reg\[2\]$}]
set v80_tck_q [get_pins -of_objects $v80_tck_reg -filter {REF_PIN_NAME == Q}]
set v80_tck_source [get_pins -of_objects $v80_tck_reg -filter {REF_PIN_NAME == C}]
create_generated_clock -name v80_jtag -source $v80_tck_source -divide_by 2 $v80_tck_q
