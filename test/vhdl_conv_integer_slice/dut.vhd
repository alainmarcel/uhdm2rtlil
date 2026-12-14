-- std_logic_arith CONV_INTEGER of a SLICE (#2080): Surelog binds
-- conv_integer(u(2 downto 0)) to the INTEGER overload, which sign-extends.
-- An UNSIGNED slice must zero-extend and a SIGNED slice sign-extend, both
-- as values and as array / bit indices (GhdlSynth issue2273 mc8051
-- control_mem's gprbit(conv_integer(..))(conv_integer(..)) <= s_bdata).
library ieee;
use ieee.std_logic_1164.all;
use ieee.std_logic_arith.all;

entity vhdl_conv_integer_slice is
  port (clk, we : in std_logic;
        u  : in unsigned(5 downto 0);
        s  : in signed(5 downto 0);
        d  : in std_logic;
        ra : in unsigned(3 downto 0);
        yu : out std_logic_vector(7 downto 0);
        ys : out std_logic_vector(7 downto 0);
        gt : out std_logic;
        qb : out unsigned(3 downto 0));
end entity;

architecture rtl of vhdl_conv_integer_slice is
  type t_g is array (15 downto 0) of unsigned(3 downto 0);
  signal g : t_g;
begin
  yu <= conv_std_logic_vector(conv_integer(u(2 downto 0)) - 4, 8);
  ys <= conv_std_logic_vector(conv_integer(s(3 downto 1)) + conv_integer(s(5 downto 4)) * 8
                               + conv_integer(s(0 downto 0)), 8);
  gt <= '1' when conv_integer(u(5 downto 2)) > 9 else '0';
  qb <= g(conv_integer(ra));

  process (clk)
  begin
    if rising_edge(clk) then
      if we = '1' then
        g(conv_integer(u(5 downto 2)))(conv_integer(u(1 downto 0))) <= d;
      end if;
    end if;
  end process;
end architecture;
