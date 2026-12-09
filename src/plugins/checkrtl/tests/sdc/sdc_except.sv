// The timing exceptions themselves (rule `sdc`, issue #1952): an
// asynchronous FIFO between wclk and rclk (Gray pointers through two-flop
// synchronizers), and a third clock clk_c that exchanges nothing with the
// other two.
module sdc_except (
    input  logic       wclk, rclk, clk_c,
    input  logic       wrst_n, rrst_n,
    input  logic       winc, rinc,
    input  logic [3:0] wdata,
    output logic [3:0] rdata,
    output logic       wfull, rempty,
    input  logic       d,
    output logic       q
);
    cdc_fifo u_fifo (.wclk(wclk), .rclk(rclk), .wrst_n(wrst_n), .rrst_n(rrst_n), .winc(winc), .rinc(rinc),
                     .wdata(wdata), .rdata(rdata), .wfull(wfull), .rempty(rempty));
    always_ff @(posedge clk_c) q <= d;
endmodule
