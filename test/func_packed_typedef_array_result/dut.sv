// A function returning a packed array of a typedef (`w64_t [7:0]`): each
// `f[i] = <64 bits>` writes ELEMENT i, not bit i (issue #1925, Pavona's
// prim_sha2_pkg::compress_multi_256 -- 504 of the 512 result bits were x).
package p;
  typedef logic [63:0] w64_t;
  typedef logic [31:0] w32_t;
  function automatic w64_t [7:0] f(input w32_t w, input w64_t [7:0] h);
    automatic w32_t t;
    t = h[7][31:0] + w;
    f[7] = {32'b0, h[6][31:0]};
    f[6] = {32'b0, h[5][31:0]};
    f[5] = {32'b0, h[4][31:0]};
    f[4] = {32'b0, h[3][31:0] + t};
    f[3] = {32'b0, h[2][31:0]};
    f[2] = {32'b0, h[1][31:0]};
    f[1] = {32'b0, h[0][31:0]};
    f[0] = {32'b0, t};
  endfunction
endpackage

module dut import p::*; (input w32_t w, input w64_t [7:0] h,
                         output w64_t [7:0] o, output logic ok);
  always_comb o = f(w, h);
  // The expected value, written without the function.
  assign ok = (o[7] == {32'b0, h[6][31:0]}) && (o[6] == {32'b0, h[5][31:0]}) &&
              (o[5] == {32'b0, h[4][31:0]}) &&
              (o[4] == {32'b0, h[3][31:0] + h[7][31:0] + w}) &&
              (o[3] == {32'b0, h[2][31:0]}) && (o[2] == {32'b0, h[1][31:0]}) &&
              (o[1] == {32'b0, h[0][31:0]}) && (o[0] == {32'b0, h[7][31:0] + w});
endmodule
