// SV core: one combinational byte step of CRC-8 (poly 0x07).
module crc8_core (input  logic [7:0] crc_in, data,
                  output logic [7:0] crc_out);
  always_comb begin
    logic [7:0] c;
    c = crc_in ^ data;
    for (int i = 0; i < 8; i++)
      c = c[7] ? ((c << 1) ^ 8'h07) : (c << 1);
    crc_out = c;
  end
endmodule
