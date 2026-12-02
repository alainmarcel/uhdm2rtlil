// A classic asynchronous FIFO: Gray-coded pointers, each crossing through a
// two-flop synchronizer.
//
// Expected: the pointer crossings are legal.  The DATA crossing is reported:
// the read side selects a storage word, written in the write clock, with a
// read-clock address.  It is safe by protocol (the word is stable when the
// read pointer reaches it) but nothing in the structure says so; a designer
// waives it.
module cdc_fifo #(parameter int AW = 2, parameter int DW = 4) (
    input  logic          wclk,
    input  logic          rclk,
    input  logic          wrst_n,
    input  logic          rrst_n,
    input  logic          winc,
    input  logic          rinc,
    input  logic [DW-1:0] wdata,
    output logic [DW-1:0] rdata,
    output logic          wfull,
    output logic          rempty
);
    logic [DW-1:0] mem [0:(1<<AW)-1];
    logic [AW:0]   wbin, wgray, rbin, rgray;
    logic [AW:0]   wbin_n, wgray_n, rbin_n, rgray_n;
    logic [AW:0]   rgray_w1, rgray_w2;   // read pointer, synchronized into wclk
    logic [AW:0]   wgray_r1, wgray_r2;   // write pointer, synchronized into rclk

    // ---- write side
    assign wbin_n  = wbin + {{AW{1'b0}}, (winc & ~wfull)};
    assign wgray_n = (wbin_n >> 1) ^ wbin_n;
    always_ff @(posedge wclk or negedge wrst_n)
        if (!wrst_n) begin
            wbin  <= '0;
            wgray <= '0;
            wfull <= 1'b0;
        end else begin
            wbin  <= wbin_n;
            wgray <= wgray_n;
            wfull <= (wgray_n == {~rgray_w2[AW:AW-1], rgray_w2[AW-2:0]});
        end
    always_ff @(posedge wclk)
        if (winc & ~wfull) mem[wbin[AW-1:0]] <= wdata;

    // read pointer into the write clock: two flops back to back
    always_ff @(posedge wclk or negedge wrst_n)
        if (!wrst_n) begin
            rgray_w1 <= '0;
            rgray_w2 <= '0;
        end else begin
            rgray_w1 <= rgray;
            rgray_w2 <= rgray_w1;
        end

    // ---- read side
    assign rbin_n  = rbin + {{AW{1'b0}}, (rinc & ~rempty)};
    assign rgray_n = (rbin_n >> 1) ^ rbin_n;
    always_ff @(posedge rclk or negedge rrst_n)
        if (!rrst_n) begin
            rbin   <= '0;
            rgray  <= '0;
            rempty <= 1'b1;
        end else begin
            rbin   <= rbin_n;
            rgray  <= rgray_n;
            rempty <= (rgray_n == wgray_r2);
        end
    always_ff @(posedge rclk) rdata <= mem[rbin[AW-1:0]];

    // write pointer into the read clock: two flops back to back
    always_ff @(posedge rclk or negedge rrst_n)
        if (!rrst_n) begin
            wgray_r1 <= '0;
            wgray_r2 <= '0;
        end else begin
            wgray_r1 <= wgray;
            wgray_r2 <= wgray_r1;
        end
endmodule
