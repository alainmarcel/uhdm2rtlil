-- VHDL wrapper: two instances of the SV shifter; the second one is fed a
-- constant shift and its outputs are left `open`, the first one drives the
-- wrapper's ports through named association in scrambled order.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_open_second_inst_sv_shifter is
  port (x    : in  std_logic_vector(15 downto 0);
        n    : in  std_logic_vector(3 downto 0);
        dir  : in  std_logic;
        y    : out std_logic_vector(15 downto 0);
        zero : out std_logic);
end entity;

architecture rtl of mixed_vhdl_open_second_inst_sv_shifter is
  component shift_core is
    port (x    : in  std_logic_vector(15 downto 0);
          n    : in  std_logic_vector(3 downto 0);
          dir  : in  std_logic;
          y    : out std_logic_vector(15 downto 0);
          zero : out std_logic);
  end component;
begin
  u_live : shift_core
    port map (zero => zero, dir => dir, y => y, n => n, x => x);
  u_dead : shift_core
    port map (x => x, n => "0011", dir => '0', y => open, zero => open);
end architecture;
