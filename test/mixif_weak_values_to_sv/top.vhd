-- VHDL masks an input with a vector of WEAK values ("HLHLHLHL") before it
-- crosses into SystemVerilog, whose 4-state logic has no weak strength.
library ieee;
use ieee.std_logic_1164.all;
entity mixif_weak_values_to_sv is
  port (op   : in  std_logic_vector(1 downto 0);
        a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of mixif_weak_values_to_sv is
  component unmask is
    port (op    : in  std_logic_vector(1 downto 0);
          am, b : in  std_logic_vector(7 downto 0);
          y     : out std_logic_vector(7 downto 0));
  end component;
  constant MASK : std_logic_vector(7 downto 0) := "HLHLHLHL";
begin
  u : unmask port map (op => op, am => to_x01(a xor MASK), b => b, y => y);
end architecture;
