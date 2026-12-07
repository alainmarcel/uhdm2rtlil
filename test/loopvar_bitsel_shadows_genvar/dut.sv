// A function-local loop variable `j` read as `j[i]` must not resolve to the
// same-named genvar of an enclosing generate loop: Surelog elaborates a genvar
// into a per-generate-instance parameter, and a bit-select base is looked up
// as a parameter BY NAME.  tnoc's tbcm_selector::one_hot_to_binary, inlined
// into tnoc_port_contller_internal next to `for (genvar j ...)`, read bit i of
// the genvar's value (0) on every iteration and its index folded to 0.
module loopvar_bitsel_shadows_genvar #(parameter int ENTRIES = 4) (
  input  logic [ENTRIES-1:0]      sel,
  input  logic [ENTRIES-1:0][4:0] a,
  output logic [ENTRIES-1:0][4:0] b,
  output logic [1:0]              idx
);
  localparam int INDEX_WIDTH = 2;

  genvar i, j;
  generate
    for (i = 0; i < ENTRIES; i = i + 1) begin : g_reorder
      for (j = 0; j < 5; j = j + 1) begin : g
        assign b[i][j] = a[i][j];
      end
    end
  endgenerate

  function automatic logic [INDEX_WIDTH-1:0] one_hot_to_binary(
    input logic [ENTRIES-1:0] select
  );
    logic [INDEX_WIDTH-1:0] index;
    logic [ENTRIES-1:0]     temp;
    for (int i = 0; i < INDEX_WIDTH; ++i) begin
      for (int j = 0; j < ENTRIES; ++j) begin
        temp[j] = select[j] & j[i];
      end
      index[i] = |temp;
    end
    one_hot_to_binary = index;
  endfunction

  always_comb idx = one_hot_to_binary(sel);
endmodule
