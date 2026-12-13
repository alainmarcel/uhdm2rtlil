-- VHDL wrapper: two identical instances of the clocked SV core run side by
-- side; each output is a conditional signal assignment picking one or the
-- other on an INPUT, which is the same value either way.
library ieee;
use ieee.std_logic_1164.all;

entity mixed_vhdl_cond_pick_sv_fsm is
  port (clk, rst, din : in  std_logic;
        hit           : out std_logic;
        st            : out std_logic_vector(1 downto 0));
end entity;

architecture rtl of mixed_vhdl_cond_pick_sv_fsm is
  component seq_core is
    port (clk, rst, din : in  std_logic;
          hit           : out std_logic;
          st            : out std_logic_vector(1 downto 0));
  end component;
  signal h1, h2   : std_logic;
  signal s1, s2   : std_logic_vector(1 downto 0);
begin
  ua : seq_core port map (clk, rst, din, h1, s1);
  ub : seq_core port map (clk => clk, rst => rst, din => din, hit => h2, st => s2);
  hit <= h1 when din = '1' else h2;
  st  <= s2 when din = '1' else s1;
end architecture;
