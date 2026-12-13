-- VHDL wrapper around the SV core: port widths from a package, the generic
-- passed through an intermediate entity whose default (3) is overridden back
-- to the package width, the operands swapped into an aggregate and out
-- again, and the opcode converted to an integer and back.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.alu_pkg.all;

entity alu_mid is
  generic (N : natural := 3);
  port (a, b : in std_logic_vector(N-1 downto 0);
        op   : in natural range 0 to 3;
        y    : out std_logic_vector(N-1 downto 0);
        z    : out std_logic);
end entity;

architecture rtl of alu_mid is
  component alu_core is
    generic (W : natural := 4);
    port (a, b : in std_logic_vector(W-1 downto 0);
          op   : in std_logic_vector(1 downto 0);
          y    : out std_logic_vector(W-1 downto 0);
          z    : out std_logic);
  end component;
  type pair_t is array (0 to 1) of std_logic_vector(N-1 downto 0);
  signal p : pair_t;
begin
  p <= (1 => a, 0 => b);
  u : alu_core
    generic map (W => N)
    port map (a => p(1), b => p(0),
              op => std_logic_vector(to_unsigned(op, 2)), y => y, z => z);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.alu_pkg.all;

entity mixed_vhdl_pkg_generic_sv_alu is
  port (a, b : in  word_t;
        op   : in  std_logic_vector(OP_W-1 downto 0);
        y    : out word_t;
        z    : out std_logic);
end entity;

architecture rtl of mixed_vhdl_pkg_generic_sv_alu is
begin
  u : entity work.alu_mid
    generic map (N => DATA_W)
    port map (a => a, b => b, op => to_integer(unsigned(op)), y => y, z => z);
end architecture;
