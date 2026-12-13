-- VHDL wrapper: the request bus is embedded in a wider vector by an
-- aggregate with a range choice and `others`, and sliced back out; the
-- grant comes back through an aggregate of single-bit choices.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_others_agg_sv_prio is
  port (req : in  std_logic_vector(6 downto 0);
        gnt : out std_logic_vector(6 downto 0);
        any : out std_logic);
end entity;

architecture rtl of mixed_vhdl_others_agg_sv_prio is
  component prio_core is
    port (req : in  std_logic_vector(6 downto 0);
          gnt : out std_logic_vector(6 downto 0);
          any : out std_logic);
  end component;
  signal wide : std_logic_vector(15 downto 0);
  signal g    : std_logic_vector(6 downto 0);
begin
  wide <= (12 downto 6 => req, others => '0');
  u : prio_core port map (req => wide(12 downto 6), gnt => g, any => any);
  gnt <= (6 => g(6), 5 => g(5), 4 => g(4), 3 => g(3), 2 => g(2),
          1 => g(1), 0 => g(0));
end architecture;
