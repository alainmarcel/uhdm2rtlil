-- Testbench: applies 16 input vectors and reports the outputs.
-- nvc --std=2008 -a dut.vhd tb_nvc.vhd -e tb_nvc -r
library ieee;
use ieee.std_logic_1164.all;

entity tb_nvc is
end entity;

architecture sim of tb_nvc is
  type vec_t is array (natural range <>) of std_logic_vector(3 downto 0);
  constant VECS : vec_t := (
    0 => "0000",
    1 => "0001",
    2 => "0010",
    3 => "0011",
    4 => "0100",
    5 => "0101",
    6 => "0110",
    7 => "0111",
    8 => "1000",
    9 => "1001",
    10 => "1010",
    11 => "1011",
    12 => "1100",
    13 => "1101",
    14 => "1110",
    15 => "1111");
  signal a : std_logic_vector(1 downto 0);
  signal b : std_logic_vector(1 downto 0);
  signal y0 : std_logic_vector(1 downto 0);
  signal y1 : std_logic_vector(1 downto 0);
  signal y2 : std_logic_vector(1 downto 0);
begin
  dut : entity work.vhdl08_if_generate_elsif port map (a => a, b => b, y0 => y0, y1 => y1, y2 => y2);
  process
  begin
    for i in VECS'range loop
      a <= VECS(i)(3 downto 2);
      b <= VECS(i)(1 downto 0);
      wait for 1 ns;
      report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "y0=" & to_string(y0) & " " & "y1=" & to_string(y1) & " " & "y2=" & to_string(y2);
    end loop;
    wait;
  end process;
end architecture;
