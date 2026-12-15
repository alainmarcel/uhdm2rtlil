// YosysHQ/yosys#603 (closed): Yosys unable to parse weird parameter definitions
// https://github.com/YosysHQ/yosys/issues/603
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
//K-input Look-Up Table
module LUT_K #(
    //The Look-up Table size (number of inputs)
    parameter K, 

    //The lut mask.  
    //Left-most (MSB) bit corresponds to all inputs logic one. 
    //Defaults to always false.
    parameter LUT_MASK={2**K{1'b0}} 
) (
    input [K-1:0] in,
    output out
);

    specify
        (in *> out) = "";
    endspecify

    assign out = LUT_MASK[in];

endmodule

