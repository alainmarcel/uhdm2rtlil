// An asynchronous FIFO whose read data leaves the module unregistered, as
// most library FIFOs have it (OpenTitan `prim_fifo_async`): the storage is
// read at the read pointer and whoever instantiates the FIFO registers the
// word, in the read clock, in another module.
//
// Expected: nothing.  The storage is written in the write clock and read at
// an address of the read clock, in a module that keeps a Gray code in both
// clocks: the storage of an asynchronous FIFO, read when the synchronized
// write pointer says the word is there.  With -all it is the crossing it
// structurally is.
//
// `plain_ram` has the same storage and no pointers: its read is a crossing.
//
// `fifo_word` is the FIFO of depth 1: one word in a register, written under
// the strobe that moves a one-bit write pointer, each pointer going through
// a synchronizer made of modules (`flop2` of two `flop`).  Nothing either.
// `held_word` has the word and the strobe but no pointer comes back: a
// crossing.
module fifo_async #(parameter int AW = 2, parameter int DW = 4) (
    input  logic          wclk, rclk, wrst_n, rrst_n, winc, rinc,
    input  logic [DW-1:0] wdata,
    output logic [DW-1:0] rdata,
    output logic          wfull, rempty
);
    logic [DW-1:0] mem [0:(1<<AW)-1];
    logic [AW:0]   wbin, wgray, rbin, rgray;
    logic [AW:0]   wbin_n, wgray_n, rbin_n, rgray_n;
    logic [AW:0]   rgray_w1, rgray_w2, wgray_r1, wgray_r2;

    assign wbin_n  = wbin + {{AW{1'b0}}, (winc & ~wfull)};
    assign wgray_n = (wbin_n >> 1) ^ wbin_n;
    always_ff @(posedge wclk or negedge wrst_n)
        if (!wrst_n) begin
            wbin <= '0; wgray <= '0; wfull <= 1'b0;
        end else begin
            wbin <= wbin_n; wgray <= wgray_n;
            wfull <= (wgray_n == {~rgray_w2[AW:AW-1], rgray_w2[AW-2:0]});
        end
    always_ff @(posedge wclk)
        if (winc & ~wfull) mem[wbin[AW-1:0]] <= wdata;
    always_ff @(posedge wclk or negedge wrst_n)
        if (!wrst_n) begin
            rgray_w1 <= '0; rgray_w2 <= '0;
        end else begin
            rgray_w1 <= rgray; rgray_w2 <= rgray_w1;
        end

    assign rbin_n  = rbin + {{AW{1'b0}}, (rinc & ~rempty)};
    assign rgray_n = (rbin_n >> 1) ^ rbin_n;
    always_ff @(posedge rclk or negedge rrst_n)
        if (!rrst_n) begin
            rbin <= '0; rgray <= '0; rempty <= 1'b1;
        end else begin
            rbin <= rbin_n; rgray <= rgray_n;
            rempty <= (rgray_n == wgray_r2);
        end
    assign rdata = mem[rbin[AW-1:0]];
    always_ff @(posedge rclk or negedge rrst_n)
        if (!rrst_n) begin
            wgray_r1 <= '0; wgray_r2 <= '0;
        end else begin
            wgray_r1 <= wgray; wgray_r2 <= wgray_r1;
        end
endmodule

// A memory written in one clock and read at an address of another: no
// pointer says when a word may be read.
module plain_ram (
    input  logic       wclk, rclk, we,
    input  logic [1:0] waddr, raddr,
    input  logic [3:0] wdata,
    output logic [3:0] rdata
);
    logic [3:0] mem [0:3];
    logic [1:0] raddr_q;
    always_ff @(posedge wclk) if (we) mem[waddr] <= wdata;
    always_ff @(posedge rclk) raddr_q <= raddr;
    assign rdata = mem[raddr_q];
endmodule

module flop (input logic clk, rst_n, d, output logic q);
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) q <= 1'b0;
        else        q <= d;
endmodule

module flop2 (input logic clk, rst_n, d, output logic q);
    logic m;
    flop u_1 (.clk, .rst_n, .d(d), .q(m));
    flop u_2 (.clk, .rst_n, .d(m), .q(q));
endmodule

module fifo_word (
    input  logic       wclk, rclk, wrst_n, rrst_n, winc, rinc,
    input  logic [3:0] wdata,
    output logic [3:0] rdata,
    output logic       wready, rvalid
);
    logic wptr, rptr, wptr_r, rptr_w, incr_w, incr_r;
    logic [3:0] word;
    assign wready = (wptr == rptr_w);
    assign incr_w = winc & wready;
    always_ff @(posedge wclk or negedge wrst_n)
        if (!wrst_n)     wptr <= 1'b0;
        else if (incr_w) wptr <= ~wptr;
    always_ff @(posedge wclk)
        if (incr_w) word <= wdata;
    flop2 u_wptr (.clk(rclk), .rst_n(rrst_n), .d(wptr), .q(wptr_r));
    assign rvalid = (rptr != wptr_r);
    assign incr_r = rinc & rvalid;
    always_ff @(posedge rclk or negedge rrst_n)
        if (!rrst_n)     rptr <= 1'b0;
        else if (incr_r) rptr <= ~rptr;
    flop2 u_rptr (.clk(wclk), .rst_n(wrst_n), .d(rptr), .q(rptr_w));
    assign rdata = word;
endmodule

// The same word and write pointer, and nothing from the read side.
module held_word (
    input  logic       wclk, rclk, wrst_n, rrst_n, winc,
    input  logic [3:0] wdata,
    output logic [3:0] rdata,
    output logic       rvalid
);
    logic wptr, wptr_r;
    logic [3:0] word;
    always_ff @(posedge wclk or negedge wrst_n)
        if (!wrst_n)   wptr <= 1'b0;
        else if (winc) wptr <= ~wptr;
    always_ff @(posedge wclk)
        if (winc) word <= wdata;
    flop2 u_wptr (.clk(rclk), .rst_n(rrst_n), .d(wptr), .q(wptr_r));
    assign rvalid = wptr_r;
    assign rdata = word;
endmodule

module reader (
    input  logic       clk, take,
    input  logic [3:0] d,
    output logic [3:0] q
);
    always_ff @(posedge clk) if (take) q <= d;
endmodule

module cdc_fifo_read (
    input  logic       wclk, rclk, wrst_n, rrst_n, winc, rinc, we,
    input  logic [1:0] waddr, raddr,
    input  logic [3:0] wdata,
    output logic [3:0] fifo_q, ram_q, word_q, held_q,
    output logic       wfull, rempty, wready, rvalid, held_valid
);
    logic [3:0] word_rdata, held_rdata;
    fifo_word u_word (.wclk, .rclk, .wrst_n, .rrst_n, .winc, .rinc, .wdata, .rdata(word_rdata), .wready, .rvalid);
    reader u_word_reader (.clk(rclk), .take(rinc), .d(word_rdata), .q(word_q));
    held_word u_held (.wclk, .rclk, .wrst_n, .rrst_n, .winc, .wdata, .rdata(held_rdata), .rvalid(held_valid));
    reader u_held_reader (.clk(rclk), .take(rinc), .d(held_rdata), .q(held_q));
    logic [3:0] fifo_rdata, ram_rdata;
    fifo_async u_fifo (.wclk, .rclk, .wrst_n, .rrst_n, .winc, .rinc, .wdata, .rdata(fifo_rdata), .wfull, .rempty);
    reader u_fifo_reader (.clk(rclk), .take(rinc & ~rempty), .d(fifo_rdata), .q(fifo_q));
    plain_ram u_ram (.wclk, .rclk, .we, .waddr, .raddr, .wdata, .rdata(ram_rdata));
    reader u_ram_reader (.clk(rclk), .take(rinc), .d(ram_rdata), .q(ram_q));
endmodule
