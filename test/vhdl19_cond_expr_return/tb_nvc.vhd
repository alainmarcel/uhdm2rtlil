-- Testbench: applies the input vectors and reports every output.
-- nvc --std=2019 -a dut.vhd tb_nvc.vhd -e tb_nvc -r
library ieee;
use ieee.std_logic_1164.all;

entity tb_nvc is
end entity;

architecture sim of tb_nvc is
  signal a : std_logic_vector(3 downto 0);
  signal b : std_logic_vector(3 downto 0);
  signal s : std_logic_vector(1 downto 0);
  signal y : std_logic_vector(3 downto 0);
begin
  dut : entity work.vhdl19_cond_expr_return port map (a => a, b => b, s => s, y => y);
  process
  begin
    a <= "0000"; b <= "0000"; s <= "00"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "1111"; b <= "1111"; s <= "11"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0101"; b <= "0101"; s <= "01"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "1010"; b <= "1010"; s <= "10"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0000"; b <= "0000"; s <= "01"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0111"; b <= "1111"; s <= "11"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0110"; b <= "1011"; s <= "01"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0001"; b <= "1101"; s <= "10"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0100"; b <= "1101"; s <= "10"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0001"; b <= "1101"; s <= "00"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "1011"; b <= "1011"; s <= "00"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "1101"; b <= "1110"; s <= "01"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "1011"; b <= "0011"; s <= "11"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0011"; b <= "1010"; s <= "10"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "1010"; b <= "0010"; s <= "11"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0110"; b <= "0011"; s <= "10"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "1100"; b <= "0101"; s <= "01"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "1100"; b <= "0000"; s <= "11"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0111"; b <= "1111"; s <= "01"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0010"; b <= "0111"; s <= "10"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0000"; b <= "0111"; s <= "11"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "1111"; b <= "1111"; s <= "11"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "1010"; b <= "1110"; s <= "00"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    a <= "0101"; b <= "1101"; s <= "01"; wait for 1 ns;
    report "VEC " & "a=" & to_string(a) & " " & "b=" & to_string(b) & " " & "s=" & to_string(s) & " " & "y=" & to_string(y);
    wait;
  end process;
end architecture;
