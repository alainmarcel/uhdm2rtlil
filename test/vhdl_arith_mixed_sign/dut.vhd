-- std_logic_arith's mixed UNSIGNED / SIGNED `+` and `-` (#2077): the
-- result is SIGNED, max(L+1, R) bits wide, the UNSIGNED operand taking a
-- zero bit.  The SystemVerilog rule (any unsigned operand makes the whole
-- operation unsigned) zero-extended the SIGNED operand, so `pc +
-- signed(r)` added 230 for r = -26 (GhdlSynth issue2273 mc8051
-- control_mem: every relative jump backwards went to the wrong address).
library ieee;
use ieee.std_logic_1164.all;
use ieee.std_logic_arith.all;

entity vhdl_arith_mixed_sign is
  port (pc : in unsigned(15 downto 0);
        r  : in std_logic_vector(7 downto 0);
        u  : in unsigned(5 downto 0);
        s  : in signed(7 downto 0);
        jmp  : out unsigned(15 downto 0);
        us_add : out signed(8 downto 0);
        su_add : out signed(8 downto 0);
        us_sub : out signed(8 downto 0);
        su_sub : out signed(8 downto 0));
end entity;

architecture rtl of vhdl_arith_mixed_sign is
begin
  jmp    <= conv_unsigned(pc + signed(r), 16);
  us_add <= conv_signed(u + s, 9);
  su_add <= conv_signed(s + u, 9);
  us_sub <= conv_signed(u - s, 9);
  su_sub <= conv_signed(s - u, 9);
end architecture;
