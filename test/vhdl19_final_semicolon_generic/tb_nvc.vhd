-- Testbench: applies the input vectors and reports every output.
-- nvc --std=2019 -a dut.vhd tb_nvc.vhd -e tb_nvc -r
library ieee;
use ieee.std_logic_1164.all;

entity tb_nvc is
end entity;

architecture sim of tb_nvc is
  signal a : std_logic_vector(3 downto 0);
  signal y : std_logic_vector(3 downto 0);
  signal z : std_logic_vector(3 downto 0);
begin
  dut : entity work.vhdl19_final_semicolon_generic port map (a => a, y => y, z => z);
  process
  begin
    a <= "0000"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "0001"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "0010"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "0011"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "0100"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "0101"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "0110"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "0111"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "1000"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "1001"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "1010"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "1011"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "1100"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "1101"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "1110"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    a <= "1111"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y=" & to_string(y) & " " & "z=" & to_string(z);
    wait;
  end process;
end architecture;
