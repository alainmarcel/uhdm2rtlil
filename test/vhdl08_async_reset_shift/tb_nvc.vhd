-- Sequential testbench: 24 clock cycles; inputs are applied before
-- each rising edge and the outputs reported after it.
-- nvc --std=2008 -a dut.vhd tb_nvc.vhd -e tb_nvc -r
library ieee;
use ieee.std_logic_1164.all;

entity tb_nvc is
end entity;

architecture sim of tb_nvc is
  signal clk : std_logic := '0';
  signal rst : std_logic;
  signal dir : std_logic;
  signal si : std_logic;
  signal q : std_logic_vector(3 downto 0);
begin
  dut : entity work.vhdl08_async_reset_shift port map (clk => clk, rst => rst, dir => dir, si => si, q => q);
  process
  begin
    rst <= '1'; dir <= '1'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 0 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 1 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '1';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 2 " & "q=" & to_string(q);
    rst <= '0'; dir <= '0'; si <= '1';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 3 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '1';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 4 " & "q=" & to_string(q);
    rst <= '0'; dir <= '0'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 5 " & "q=" & to_string(q);
    rst <= '0'; dir <= '0'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 6 " & "q=" & to_string(q);
    rst <= '0'; dir <= '0'; si <= '1';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 7 " & "q=" & to_string(q);
    rst <= '0'; dir <= '0'; si <= '1';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 8 " & "q=" & to_string(q);
    rst <= '0'; dir <= '0'; si <= '1';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 9 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '1';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 10 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 11 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 12 " & "q=" & to_string(q);
    rst <= '1'; dir <= '1'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 13 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '1';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 14 " & "q=" & to_string(q);
    rst <= '0'; dir <= '0'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 15 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 16 " & "q=" & to_string(q);
    rst <= '0'; dir <= '0'; si <= '1';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 17 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 18 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '1';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 19 " & "q=" & to_string(q);
    rst <= '0'; dir <= '0'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 20 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '1';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 21 " & "q=" & to_string(q);
    rst <= '0'; dir <= '1'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 22 " & "q=" & to_string(q);
    rst <= '0'; dir <= '0'; si <= '0';
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 23 " & "q=" & to_string(q);
    wait;
  end process;
end architecture;
