-- VHDL core: add or subtract, chosen by a BOOLEAN generic; a second boolean
-- generic registers the result.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity as_core is
  generic (SUB : boolean := false; REG : boolean := false);
  port (clk  : in  std_logic;
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of as_core is
  signal r : std_logic_vector(7 downto 0);
begin
  r <= std_logic_vector(unsigned(a) - unsigned(b)) when SUB else
       std_logic_vector(unsigned(a) + unsigned(b));
  g_reg : if REG generate
    process (clk) begin
      if rising_edge(clk) then y <= r; end if;
    end process;
  end generate;
  g_comb : if not REG generate
    y <= r;
  end generate;
end architecture;
