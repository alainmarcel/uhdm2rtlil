-- GHDL simulation: vhdl_protected_type and vhdl_protected_type_ref agree.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb is end;

architecture sim of tb is
  signal clk, sof : std_logic := '0';
  signal d : std_logic_vector(3 downto 0) := "0000";
  signal o1, g1, o2, g2 : std_logic_vector(7 downto 0);
begin
  u1 : entity work.vhdl_protected_type port map (clk, sof, d, o1, g1);
  u2 : entity work.vhdl_protected_type_ref port map (clk, sof, d, o2, g2);
  process
    variable x : unsigned(15 downto 0) := x"ace1";
  begin
    for i in 0 to 400 loop
      x := x(14 downto 0) & (x(15) xor x(13) xor x(12) xor x(10));
      d <= std_logic_vector(x(3 downto 0));
      if x(7 downto 4) = "0000" then sof <= '1'; else sof <= '0'; end if;
      wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0';
      assert o1 = o2 and g1 = g2 report "mismatch at " & integer'image(i) severity failure;
    end loop;
    report "tb: 401 cycles agree";
    wait;
  end process;
end;
