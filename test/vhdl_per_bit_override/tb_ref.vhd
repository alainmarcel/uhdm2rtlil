-- `ghdl -a --std=08 dut.vhd ref.vhd tb_ref.vhd; ghdl -e --std=08 tb_ref; ghdl -r --std=08 tb_ref`:
-- the GHDL SIMULATOR checks that ovr_overlap_ref (ref.vhd) behaves as
-- ovr_overlap (dut.vhd) on 4000 random steps where the clock, sel and en
-- change independently.
library ieee;
use ieee.std_logic_1164.all;
use ieee.math_real.all;
use ieee.numeric_std.all;
entity tb_ref is end;
architecture sim of tb_ref is
  signal clk, sel, en, x : std_logic := '0';
  signal din : std_logic_vector(7 downto 0) := (others => '0');
  signal d2 : std_logic_vector(3 downto 0) := (others => '0');
  signal dout, rout : std_logic_vector(7 downto 0);
begin
  dut : entity work.ovr_overlap port map (clk, din, d2, sel, en, x, dout);
  ref : entity work.ovr_overlap_ref port map (clk, din, d2, sel, en, x, rout);
  process
    variable s1, s2 : positive := 7;
    variable r : real;
    impure function rb(p : real) return std_logic is
    begin
      uniform(s1, s2, r);
      if r < p then return '1'; else return '0'; end if;
    end;
  begin
    for i in 0 to 3999 loop
      -- one input group changes per step, so clock and controls interleave
      uniform(s1, s2, r);
      if r < 0.3 then clk <= not clk;
      elsif r < 0.45 then sel <= rb(0.4);
      elsif r < 0.6 then en <= rb(0.4);
      else
        x <= rb(0.5);
        for b in 0 to 7 loop din(b) <= rb(0.5); end loop;
        for b in 0 to 3 loop d2(b) <= rb(0.5); end loop;
      end if;
      wait for 10 ns;
      if i > 40 then
        assert dout = rout report "ovr_overlap differs from ovr_overlap_ref" severity failure;
      end if;
    end loop;
    wait;
  end process;
end;
