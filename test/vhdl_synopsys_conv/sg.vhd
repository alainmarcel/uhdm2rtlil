-- std_logic_signed: conv_integer of a std_logic_vector is SIGNED.
library ieee;
use ieee.std_logic_1164.all;
use ieee.std_logic_arith.all;
use ieee.std_logic_signed.all;

entity syn_sg is
  port (a  : in  std_logic_vector(7 downto 0);
        sv : out std_logic_vector(11 downto 0));
end;

architecture rtl of syn_sg is
begin
  sv <= conv_std_logic_vector(conv_integer(a), 12);
end;
