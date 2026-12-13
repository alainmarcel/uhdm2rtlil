-- VHDL-2008 matching case (case?) with '-' don't-care choices inside a
-- process(all): a priority encoder.  Expected values: nvc (tb_nvc.vhd).
library ieee;
use ieee.std_logic_1164.all;

entity vhdl08_case_q_dontcare is
  port (req : in  std_logic_vector(3 downto 0);
        sel : in  std_logic;
        idx : out std_logic_vector(1 downto 0);
        vld : out std_logic);
end entity;

architecture rtl of vhdl08_case_q_dontcare is
begin
  process (all)
  begin
    vld <= '1';
    case? req is
      when "1---" => idx <= "11";
      when "01--" => idx <= "10";
      when "001-" => idx <= "01";
      when "0001" => idx <= "00";
      when others => idx <= sel & sel; vld <= '0';
    end case?;
  end process;
end architecture;
