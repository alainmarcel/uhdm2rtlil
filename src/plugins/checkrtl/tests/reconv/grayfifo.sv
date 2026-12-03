// The pointer crossing of an asynchronous FIFO: a Gray pointer loaded through
// several branches (increment, reload, reset), synchronized bit by bit and
// compared; and a reset flag synchronized next to it.
module grayfifo (input wire s_clk, input wire s_rst, input wire m_clk, input wire wr, input wire reload,
                 input wire [3:0] commit, output reg full, output reg busy);
  function [3:0] bin2gray(input [3:0] b);
    bin2gray = b ^ (b >> 1);
  endfunction

  reg [3:0] wr_ptr_reg = 0, wr_ptr_gray_reg = 0, wr_ptr_temp;
  reg [3:0] gray_sync1_reg = 0, gray_sync2_reg = 0;
  reg rst_sync1_reg = 1, rst_sync2_reg = 1, rst_sync3_reg = 1;

  always @(posedge s_clk) begin
    if (reload) begin
      wr_ptr_temp = commit;
      wr_ptr_reg <= wr_ptr_temp;
      wr_ptr_gray_reg <= bin2gray(wr_ptr_temp);
    end else if (wr) begin
      wr_ptr_temp = wr_ptr_reg + 1;
      wr_ptr_reg <= wr_ptr_temp;
      wr_ptr_gray_reg <= bin2gray(wr_ptr_temp);
    end
    if (s_rst) begin
      wr_ptr_reg <= 0;
      wr_ptr_gray_reg <= 0;
    end
  end

  // the flag only follows its reset
  always @(posedge s_clk or posedge s_rst)
    if (s_rst) rst_sync1_reg <= 1'b1;
    else       rst_sync1_reg <= 1'b0;

  always @(posedge m_clk) begin
    gray_sync1_reg <= wr_ptr_gray_reg;
    gray_sync2_reg <= gray_sync1_reg;
    rst_sync2_reg <= rst_sync1_reg;
    rst_sync3_reg <= rst_sync2_reg;
    full <= (gray_sync2_reg == 4'b1100) && !rst_sync3_reg;
    busy <= |gray_sync2_reg;
  end
endmodule
