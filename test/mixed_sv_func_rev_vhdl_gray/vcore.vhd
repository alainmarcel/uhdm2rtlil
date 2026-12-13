-- The VHDL core: binary to Gray and Gray to binary of the same width.
library ieee;
use ieee.std_logic_1164.all;

entity gray_core is
  generic (W : natural := 6);
  port (b : in  std_logic_vector(W-1 downto 0);
        g : in  std_logic_vector(W-1 downto 0);
        gb : out std_logic_vector(W-1 downto 0);
        bg : out std_logic_vector(W-1 downto 0));
end entity;

architecture rtl of gray_core is
begin
  gb <= b xor ('0' & b(W-1 downto 1));
  process (g)
    variable acc : std_logic;
  begin
    acc := '0';
    for i in W-1 downto 0 loop
      acc := acc xor g(i);
      bg(i) <= acc;
    end loop;
  end process;
end architecture;
