-- vhdl_protected_type without the protected type: the reference GHDL
-- synthesizes (it cannot synthesize a protected type).  tb.vhd checks the two
-- agree under GHDL's simulator.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl_protected_type_ref is
  port (clk : in  std_logic;
        sof : in  std_logic;
        d   : in  std_logic_vector(3 downto 0);
        o   : out std_logic_vector(7 downto 0);
        g   : out std_logic_vector(7 downto 0));
end;

architecture rtl of vhdl_protected_type_ref is
begin
  process (clk)
    variable reg : std_logic_vector(7 downto 0) := x"00";
  begin
    if rising_edge(clk) then
      if sof = '1' then
        reg := x"a5";
      end if;
      reg := (reg(6 downto 0) & reg(7)) xor ("0000" & d);
      o <= reg;
      g <= reg xor x"0f";
    end if;
  end process;
end;
