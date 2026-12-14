-- Statements beside the edge `if` in the ELSE of an async reset (#2027,
-- GhdlSynth issue2273 mc8051's p_write_ram: `else ram_en_o <= '1'; if
-- Rising_Edge(clk) and cen = '1' then ...`).  They run on every
-- activation, so what they drive is combinational (`en_o = not reset`,
-- `s = reset ? 0 : d xor e`), and the edge `if` is an async-reset flop --
-- as GHDL synthesises it.  The process was refused.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity vhdl_reset_else_side_stmt is
  port (clk, reset, cen : in std_logic;
        d, e : in unsigned(3 downto 0);
        en_o : out std_logic;
        s    : out unsigned(3 downto 0);
        q    : out unsigned(3 downto 0));
end entity;

architecture rtl of vhdl_reset_else_side_stmt is
  signal c : unsigned(3 downto 0);
begin
  process (reset, clk, cen)
  begin
    if reset = '1' then
      en_o <= '0';
      c <= x"0";
      s <= x"0";
    else
      en_o <= '1';
      if rising_edge(clk) and cen = '1' then
        case d(1 downto 0) is
          when "01" => c <= c + d;
          when others => null;
        end case;
      end if;
      s <= d xor e;
    end if;
  end process;
  q <= c;
end architecture;
