-- The GHDL reference of dut.vhd.  GHDL's synthesis of ovr_overlap is wrong
-- (it turns the edge into a constant and bits 3:1 into a combinational
-- loop), so ovr_overlap_ref writes the same behaviour in the if / elsif form
-- GHDL synthesizes: per region, the LATER override first.  tb_ref.vhd checks
-- under `ghdl -r` that ovr_overlap and ovr_overlap_ref agree.
library ieee;
use ieee.std_logic_1164.all;
entity ovr_overlap_ref is
  port (clk : in std_logic; din : in std_logic_vector(7 downto 0);
        d2 : in std_logic_vector(3 downto 0); sel, en, x : in std_logic;
        dout : out std_logic_vector(7 downto 0));
end;
architecture rtl of ovr_overlap_ref is
  signal hi : std_logic_vector(7 downto 4);
  signal b32 : std_logic_vector(3 downto 2);
  signal b1, b0 : std_logic;
begin
  process (clk) begin
    if rising_edge(clk) then hi <= din(7 downto 4); end if;
  end process;
  process (clk, sel, d2) begin
    if sel = '1' then b32 <= d2(3 downto 2); b0 <= d2(0);
    elsif rising_edge(clk) then b32 <= din(3 downto 2); b0 <= din(0);
    end if;
  end process;
  process (clk, sel, en, d2, x) begin
    if en = '1' then b1 <= x;
    elsif sel = '1' then b1 <= d2(1);
    elsif rising_edge(clk) then b1 <= din(1);
    end if;
  end process;
  dout <= hi & b32 & b1 & b0;
end;

library ieee;
use ieee.std_logic_1164.all;
entity vhdl_per_bit_override_ref is
  port (clk : in std_logic; din : in std_logic_vector(7 downto 0);
        d2 : in std_logic_vector(3 downto 0); sel, en, x : in std_logic;
        y1, y2, y3 : out std_logic_vector(7 downto 0);
        y4 : out std_logic_vector(3 downto 0));
end;
architecture rtl of vhdl_per_bit_override_ref is
begin
  u1 : entity work.ovr_cond port map (clk, din, d2, sel, y1);
  u2 : entity work.ovr_uncond port map (clk, din, d2(1), y2);
  u3 : entity work.ovr_overlap_ref port map (clk, din, d2, sel, en, x, y3);
  u4 : entity work.ovr_whole port map (clk, din(3 downto 0), d2, y4);
end;
