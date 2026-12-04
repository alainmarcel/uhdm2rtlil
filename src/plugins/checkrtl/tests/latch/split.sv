// Two always_comb blocks that each write one half of a packed array: no latch.
// `lat` in the third block is a real one.
module split(input logic [1:0][2:1] a, b, output logic [1:0][2:1] re,
             input logic en, output logic lat);
    always_comb begin
        for (int unsigned i = 0; i < 3; i++) begin
            if (i == 0) begin
            end else begin
                re[0][i] = a[0][i] | b[0][i];
            end
        end
    end
    always_comb begin
        for (int unsigned i = 1; i < 3; i++) begin
            re[1][i] = a[1][i] & b[1][i];
        end
    end
    always_comb begin
        if (en)
            lat = a[0][1];
    end
endmodule
