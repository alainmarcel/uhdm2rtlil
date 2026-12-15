library ieee;
use ieee.std_logic_1164.all;

-- GHDL issue2746: some bits of a clocked signal are overridden after the
-- edge `if`.  Each override region is its own flop (or wire); the other
-- bits stay plain flops.
entity ovr_cond is
  port (clk : in std_logic; din : in std_logic_vector(7 downto 0);
        d2 : in std_logic_vector(3 downto 0); sel : in std_logic;
        dout : out std_logic_vector(7 downto 0));
end;
architecture rtl of ovr_cond is
begin
  process (clk, d2, sel)
  begin
    if rising_edge(clk) then
      dout <= din;
    end if;
    if sel = '1' then
      dout(3 downto 0) <= d2;
      dout(6) <= '0';
    end if;
  end process;
end;

library ieee;
use ieee.std_logic_1164.all;
-- Unconditional overrides: those bits are combinational.
entity ovr_uncond is
  port (clk : in std_logic; din : in std_logic_vector(7 downto 0);
        d2 : in std_logic;
        dout : out std_logic_vector(7 downto 0));
end;
architecture rtl of ovr_uncond is
begin
  process (clk, d2)
  begin
    if rising_edge(clk) then
      dout <= din;
    end if;
    dout(0) <= d2;
    dout(6) <= not d2;
  end process;
end;

library ieee;
use ieee.std_logic_1164.all;
-- Two overlapping overrides under different controls: bit 1 has both.
entity ovr_overlap is
  port (clk : in std_logic; din : in std_logic_vector(7 downto 0);
        d2 : in std_logic_vector(3 downto 0); sel, en, x : in std_logic;
        dout : out std_logic_vector(7 downto 0));
end;
architecture rtl of ovr_overlap is
begin
  process (clk, d2, sel, en, x)
  begin
    if rising_edge(clk) then
      dout <= din;
    end if;
    if sel = '1' then
      dout(3 downto 0) <= d2;
    end if;
    if en = '1' then
      dout(1) <= x;
    end if;
  end process;
end;

library ieee;
use ieee.std_logic_1164.all;
-- A whole-signal override after the edge: the flop is dead.
entity ovr_whole is
  port (clk : in std_logic; din, d2 : in std_logic_vector(3 downto 0);
        dout : out std_logic_vector(3 downto 0));
end;
architecture rtl of ovr_whole is
begin
  process (clk, d2)
  begin
    if rising_edge(clk) then
      dout <= din;
    end if;
    dout <= not d2;
  end process;
end;

library ieee;
use ieee.std_logic_1164.all;
entity vhdl_per_bit_override is
  port (clk : in std_logic; din : in std_logic_vector(7 downto 0);
        d2 : in std_logic_vector(3 downto 0); sel, en, x : in std_logic;
        y1, y2, y3 : out std_logic_vector(7 downto 0);
        y4 : out std_logic_vector(3 downto 0));
end;
architecture rtl of vhdl_per_bit_override is
begin
  u1 : entity work.ovr_cond port map (clk, din, d2, sel, y1);
  u2 : entity work.ovr_uncond port map (clk, din, d2(1), y2);
  u3 : entity work.ovr_overlap port map (clk, din, d2, sel, en, x, y3);
  u4 : entity work.ovr_whole port map (clk, din(3 downto 0), d2, y4);
end;
