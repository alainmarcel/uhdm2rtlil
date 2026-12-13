-- The VHDL core: a 4 x 6-bit register file, one write port and two
-- combinational read ports.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity rf_core is
  port (clk, we       : in  std_logic;
        wa, ra0, ra1  : in  std_logic_vector(1 downto 0);
        wd            : in  std_logic_vector(5 downto 0);
        rd0, rd1      : out std_logic_vector(5 downto 0));
end entity;

architecture rtl of rf_core is
  type rf_t is array (0 to 3) of std_logic_vector(5 downto 0);
  signal rf : rf_t := (others => (others => '0'));
begin
  process (clk)
  begin
    if rising_edge(clk) then
      if we = '1' then
        rf(to_integer(unsigned(wa))) <= wd;
      end if;
    end if;
  end process;
  rd0 <= rf(to_integer(unsigned(ra0)));
  rd1 <= rf(to_integer(unsigned(ra1)));
end architecture;
