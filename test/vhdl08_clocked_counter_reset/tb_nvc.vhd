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
  signal en : std_logic;
  signal ld : std_logic;
  signal d : std_logic_vector(3 downto 0);
  signal q : std_logic_vector(3 downto 0);
  signal wrap : std_logic;
begin
  dut : entity work.vhdl08_clocked_counter_reset port map (clk => clk, rst => rst, en => en, ld => ld, d => d, q => q, wrap => wrap);
  process
  begin
    rst <= '1'; en <= '1'; ld <= '1'; d <= "1101";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 0 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "0011";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 1 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "1000";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 2 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '0'; ld <= '0'; d <= "1010";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 3 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '0'; ld <= '0'; d <= "0000";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 4 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '1'; d <= "0110";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 5 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "1010";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 6 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "0001";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 7 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "0111";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 8 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "1110";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 9 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "1100";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 10 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "0101";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 11 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '1'; d <= "1000";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 12 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '1'; en <= '1'; ld <= '0'; d <= "0110";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 13 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "1100";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 14 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "0111";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 15 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '1'; d <= "1110";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 16 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "0100";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 17 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "1011";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 18 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "0101";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 19 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "0100";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 20 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "0111";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 21 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '1'; ld <= '0'; d <= "0010";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 22 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    rst <= '0'; en <= '0'; ld <= '0'; d <= "1111";
    wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
    report "CYC 23 " & "q=" & to_string(q) & " " & "wrap=" & to_string(wrap);
    wait;
  end process;
end architecture;
