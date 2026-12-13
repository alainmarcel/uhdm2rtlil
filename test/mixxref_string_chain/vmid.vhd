-- The VHDL level relays its STRING generic to the SV leaf.
library ieee;
use ieee.std_logic_1164.all;
entity vstr is
  generic (MODE : string := "ADD");
  port (a, b : in  std_logic_vector(7 downto 0);
        y    : out std_logic_vector(7 downto 0));
end entity;
architecture rtl of vstr is
  component op_sv is
    generic (OP : string := "ADD");
    port (a, b : in  std_logic_vector(7 downto 0);
          y    : out std_logic_vector(7 downto 0));
  end component;
begin
  u_s : op_sv generic map (OP => MODE) port map (a => a, b => b, y => y);
end architecture;
