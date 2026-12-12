-- The Synopsys packages (std_logic_arith / std_logic_unsigned /
-- std_logic_signed / std_logic_misc), which Surelog binds into library
-- ieee: conversions extend by the TYPE of the bound overload's operand,
-- ext / sxt always zero / sign extend, *_reduce are reductions.
library ieee;
use ieee.std_logic_1164.all;
use ieee.std_logic_arith.all;
use ieee.std_logic_misc.all;

entity vhdl_synopsys_conv is
  port (a    : in  std_logic_vector(7 downto 0);
        s    : in  signed(5 downto 0);
        u    : in  unsigned(5 downto 0);
        b    : in  std_logic_vector(3 downto 0);
        cs   : out std_logic_vector(9 downto 0);   -- signed -> slv, sign-extended
        cu   : out std_logic_vector(9 downto 0);   -- (unsigned -> slv, zero-extended) xor cs
        ci   : out std_logic_vector(9 downto 0);   -- conv_integer(signed) -> slv
        cn   : out std_logic_vector(3 downto 0);   -- integer -> slv, truncated
        us   : out unsigned(9 downto 0);           -- conv_unsigned(signed)
        ss   : out std_logic_vector(9 downto 0);   -- conv_signed(unsigned) xor cs
        ex   : out std_logic_vector(11 downto 0);  -- ext xor (sxt rotated by 5)
        sx   : out std_logic_vector(11 downto 0);  -- sxt
        sv   : out std_logic_vector(11 downto 0);  -- std_logic_signed.conv_integer
        r_and, r_or, r_xor, r_nand, r_nor, r_xnor : out std_logic);
end;

architecture rtl of vhdl_synopsys_conv is
  -- A zero-extension's high bits are constant; XORed with a sign-extended
  -- value they stay observable (a wrong extension flips them).
  signal cs_i : std_logic_vector(9 downto 0);
  signal sx_i : std_logic_vector(11 downto 0);
begin
  cs_i <= conv_std_logic_vector(s, 10);
  cs <= cs_i;
  cu <= conv_std_logic_vector(u, 10) xor cs_i;
  ci <= conv_std_logic_vector(conv_integer(s) + 1, 10);
  cn <= conv_std_logic_vector(conv_integer(u) - 3, 4);
  us <= conv_unsigned(s, 10);
  ss <= std_logic_vector(conv_signed(u, 10)) xor cs_i;
  sx_i <= sxt(a, 12);
  sx <= sx_i;
  ex <= ext(a, 12) xor (sx_i(4 downto 0) & sx_i(11 downto 5));
  u_sg : entity work.syn_sg port map (a => a, sv => sv);
  r_and  <= and_reduce(b);
  r_or   <= or_reduce(b);
  r_xor  <= xor_reduce(b);
  r_nand <= nand_reduce(b);
  r_nor  <= nor_reduce(b);
  r_xnor <= xnor_reduce(b);
end;
