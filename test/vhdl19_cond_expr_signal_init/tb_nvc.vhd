-- Clocked testbench: prints q before the first edge (the initial value), then
-- after each rising edge with the rst / d applied in that cycle.
-- nvc --std=2019 -a dut.vhd tb_nvc.vhd -e tb_nvc -r
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_nvc is
end entity;
architecture sim of tb_nvc is
  signal clk : std_logic := '0';
  signal rst : std_logic := '0';
  signal d, q : std_logic_vector(3 downto 0);
  type vec_t is array (natural range <>) of std_logic_vector(4 downto 0);
  -- rst & d per cycle
  constant V : vec_t := ("00011", "00101", "11111", "00000", "00001", "01110",
                         "01001", "10110", "00111", "01000", "01111", "00010",
                         "11010", "01100", "00011", "01011", "00110", "00100");
begin
  dut : entity work.vhdl19_cond_expr_signal_init port map (clk, rst, d, q);
  process
  begin
    wait for 1 ns;
    report "INIT q=" & to_string(q);
    for i in V'range loop
      rst <= V(i)(4); d <= V(i)(3 downto 0);
      wait for 1 ns; clk <= '1'; wait for 1 ns; clk <= '0';
      report "CYC " & integer'image(i + 1) & " rst=" & to_string(V(i)(4)) &
             " d=" & to_string(V(i)(3 downto 0)) & " q=" & to_string(q);
    end loop;
    wait;
  end process;
end architecture;
