-- VHDL wrapper: the data bus is bit-reversed by one for-generate and
-- reversed back by a second, the output likewise, around an SV mux.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_genfor_bitrev_sv_mux is
  port (d   : in  std_logic_vector(31 downto 0);
        sel : in  std_logic_vector(1 downto 0);
        inv : in  std_logic;
        y   : out std_logic_vector(7 downto 0));
end entity;

architecture rtl of mixed_vhdl_genfor_bitrev_sv_mux is
  component mux4_core is
    port (d   : in  std_logic_vector(31 downto 0);
          sel : in  std_logic_vector(1 downto 0);
          inv : in  std_logic;
          y   : out std_logic_vector(7 downto 0));
  end component;
  signal dr, db : std_logic_vector(31 downto 0);
  signal yr, yc : std_logic_vector(7 downto 0);
begin
  g_rev : for i in 0 to 31 generate
    dr(i) <= d(31 - i);
  end generate;
  g_back : for i in 31 downto 0 generate
    db(31 - i) <= dr(i);
  end generate;
  u : mux4_core port map (d => db, sel => sel, inv => inv, y => yc);
  g_yr : for i in yc'range generate
    yr(7 - i) <= yc(i);
  end generate;
  g_yb : for i in yr'range generate
    y(i) <= yr(7 - i);
  end generate;
end architecture;
