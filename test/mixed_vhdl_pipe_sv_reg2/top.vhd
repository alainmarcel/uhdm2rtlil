-- VHDL wrapper around a pipelined SV core: the operands are handed over
-- through ascending-range signals (a positional assignment reverses the
-- index order, a second one restores it) and the output through a
-- concatenation of its two halves.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_pipe_sv_reg2 is
  port (clk, rst : in  std_logic;
        a, b     : in  std_logic_vector(3 downto 0);
        c        : in  std_logic_vector(7 downto 0);
        q        : out std_logic_vector(7 downto 0);
        vld      : out std_logic);
end entity;

architecture rtl of mixed_vhdl_pipe_sv_reg2 is
  component mac2_core is
    port (clk, rst : in  std_logic;
          a, b     : in  std_logic_vector(3 downto 0);
          c        : in  std_logic_vector(7 downto 0);
          q        : out std_logic_vector(7 downto 0);
          vld      : out std_logic);
  end component;
  signal au, bu : std_logic_vector(0 to 3);
  signal ad, bd : std_logic_vector(3 downto 0);
  signal qc     : std_logic_vector(7 downto 0);
begin
  au <= a;  bu <= b;      -- au(0) = a(3) ...
  ad <= au; bd <= bu;     -- ... and back: ad(3) = au(0) = a(3)
  u : mac2_core port map (clk => clk, rst => rst, a => ad, b => bd, c => c,
                          q => qc, vld => vld);
  q <= qc(7 downto 4) & qc(3 downto 0);
end architecture;
