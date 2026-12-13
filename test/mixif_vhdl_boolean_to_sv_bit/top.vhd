-- VHDL boolean generics (a literal and a comparison) drive SV bit
-- parameters: true -> 1, false -> 0.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_vhdl_boolean_to_sv_bit is
  port (a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_vhdl_boolean_to_sv_bit is
  constant LANES : natural := 2;
  component as_sv is
    generic (SUB : boolean; SWAP : boolean);
    port (a, b : in  std_logic_vector(7 downto 0);
          y    : out std_logic_vector(7 downto 0));
  end component;
begin
  u : as_sv generic map (SUB => true, SWAP => LANES > 1)
            port map (a => a, b => b, y => y);
end architecture;
