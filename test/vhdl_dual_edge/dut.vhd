-- `if rising_edge(clk) then A elsif falling_edge(clk) then B end if;`
-- (GhdlSynth issue2438 repro5, #2027): two flops on the two edges of one
-- clock.  GHDL synthesizes it with its own gate_mdff primitive, which
-- yosys cannot read, so the shape is asserted structurally.
library ieee;
use ieee.std_logic_1164.all;

entity vhdl_dual_edge is
  port (clk    : in  std_logic;
        da, db : in  std_logic_vector(1 downto 0);
        qa, qb : out std_logic_vector(1 downto 0));
end;

architecture rtl of vhdl_dual_edge is
begin
  process (clk) is
  begin
    if rising_edge(clk) then
      qa <= da;
    elsif falling_edge(clk) then
      qb <= db;
    end if;
  end process;
end;
