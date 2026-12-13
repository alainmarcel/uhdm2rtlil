-- Testbench: applies the input vectors and reports every output.
-- nvc --std=2019 -a dut.vhd tb_nvc.vhd -e tb_nvc -r
library ieee;
use ieee.std_logic_1164.all;

entity tb_nvc is
end entity;

architecture sim of tb_nvc is
  signal a : std_logic_vector(3 downto 0);
  signal y4 : std_logic_vector(3 downto 0);
  signal y6 : std_logic_vector(3 downto 0);
  signal y8 : std_logic_vector(3 downto 0);
begin
  dut : entity work.vhdl19_cond_expr_init port map (a => a, y4 => y4, y6 => y6, y8 => y8);
  process
  begin
    a <= "0000"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "0001"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "0010"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "0011"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "0100"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "0101"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "0110"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "0111"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "1000"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "1001"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "1010"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "1011"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "1100"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "1101"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "1110"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    a <= "1111"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "y4=" & to_string(y4) & " " & "y6=" & to_string(y6) & " " & "y8=" & to_string(y8);
    wait;
  end process;
end architecture;
