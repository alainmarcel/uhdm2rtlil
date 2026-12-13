-- VHDL core with unresolved STD_ULOGIC / STD_ULOGIC_VECTOR ports.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity ul_core is
  port (clk : in  std_ulogic;
        d   : in  std_ulogic_vector(7 downto 0);
        q   : out std_ulogic_vector(7 downto 0);
        odd : out std_ulogic);
end entity;
architecture rtl of ul_core is
  signal r : std_ulogic_vector(7 downto 0);
begin
  process (clk) begin
    if rising_edge(clk) then
      r <= std_ulogic_vector(unsigned(r) + unsigned(d));
    end if;
  end process;
  q   <= r;
  odd <= r(0);
end architecture;
