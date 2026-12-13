-- VHDL wrapper: operands go std_logic_vector -> signed -> unsigned ->
-- std_logic_vector inside the port map, and the product back through
-- signed(...) and std_logic_vector(...): casts that cancel.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity mixed_vhdl_signed_cast_sv_mult is
  port (a, b : in  std_logic_vector(5 downto 0);
        p    : out std_logic_vector(11 downto 0);
        neg  : out std_logic);
end entity;

architecture rtl of mixed_vhdl_signed_cast_sv_mult is
  component smul_core is
    port (a, b : in  std_logic_vector(5 downto 0);
          p    : out std_logic_vector(11 downto 0);
          neg  : out std_logic);
  end component;
  signal ps : signed(11 downto 0);
  signal pv : std_logic_vector(11 downto 0);
begin
  u : smul_core
    port map (a => std_logic_vector(unsigned(signed(a))),
              b => std_logic_vector(signed(unsigned(b))),
              p => pv, neg => neg);
  ps <= signed(pv);
  p  <= std_logic_vector(unsigned(ps));
end architecture;
