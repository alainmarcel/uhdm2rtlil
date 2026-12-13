-- VHDL wrapper: the width generic travels through THREE entities, each
-- with a different default (3, 5, 2) that the level above overrides; the
-- middle level also overrides STEP and the inner level restores it.
library ieee;
use ieee.std_logic_1164.all;

entity cnt_l3 is
  generic (W : natural := 2; S : natural := 7);
  port (clk, rst, en, up, ld : in std_logic;
        d : in std_logic_vector(W-1 downto 0);
        q : out std_logic_vector(W-1 downto 0);
        tc : out std_logic);
end entity;
architecture rtl of cnt_l3 is
  component cnt_core is
    generic (W : natural := 4; STEP : natural := 1);
    port (clk, rst, en, up, ld : in std_logic;
          d : in std_logic_vector(W-1 downto 0);
          q : out std_logic_vector(W-1 downto 0);
          tc : out std_logic);
  end component;
begin
  u : cnt_core generic map (W => W, STEP => S - 6)
    port map (clk => clk, rst => rst, en => en, up => up, ld => ld, d => d, q => q, tc => tc);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
entity cnt_l2 is
  generic (W2 : natural := 5);
  port (clk, rst, en, up, ld : in std_logic;
        d : in std_logic_vector(W2-1 downto 0);
        q : out std_logic_vector(W2-1 downto 0);
        tc : out std_logic);
end entity;
architecture rtl of cnt_l2 is
begin
  u : entity work.cnt_l3 generic map (W => W2, S => 7)
    port map (clk, rst, en, up, ld, d, q, tc);
end architecture;

library ieee;
use ieee.std_logic_1164.all;
entity mixed_vhdl_three_level_generic_sv_counter is
  port (clk, rst, en, up, ld : in std_logic;
        d : in std_logic_vector(5 downto 0);
        q : out std_logic_vector(5 downto 0);
        tc : out std_logic);
end entity;
architecture rtl of mixed_vhdl_three_level_generic_sv_counter is
begin
  u : entity work.cnt_l2 generic map (W2 => 6)
    port map (clk => clk, rst => rst, en => en, up => up, ld => ld, d => d, q => q, tc => tc);
end architecture;
