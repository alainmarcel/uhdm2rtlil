-- Exhaustive testbench: prints the outputs for every input vector.
-- nvc --std=2008 -a dut.vhd tb_nvc.vhd -e tb_nvc -r
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_nvc is
end entity;

architecture sim of tb_nvc is
  signal req : std_logic_vector(3 downto 0);
  signal sel : std_logic;
  signal idx : std_logic_vector(1 downto 0);
  signal vld : std_logic;
begin
  dut : entity work.vhdl08_case_q_dontcare port map (req, sel, idx, vld);
  process
    variable v : unsigned(4 downto 0);
  begin
    for i in 0 to 31 loop
      v := to_unsigned(i, 5);
      req <= std_logic_vector(v(3 downto 0));
      sel <= v(4);
      wait for 1 ns;
      report "VEC req=" & to_string(req) & " sel=" & to_string(sel) &
             " idx=" & to_string(idx) & " vld=" & to_string(vld);
    end loop;
    wait;
  end process;
end architecture;
