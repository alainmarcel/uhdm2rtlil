-- VHDL core declared in UPPER/mixed case: VHDL folds basic identifiers to
-- lower case, so it is the entity shift_core with ports d_in, amt, d_out.
LIBRARY IEEE;
USE IEEE.STD_LOGIC_1164.ALL;
USE IEEE.NUMERIC_STD.ALL;
ENTITY Shift_Core IS
  PORT (D_In  : IN  STD_LOGIC_VECTOR(7 DOWNTO 0);
        Amt   : IN  STD_LOGIC_VECTOR(2 DOWNTO 0);
        D_Out : OUT STD_LOGIC_VECTOR(7 DOWNTO 0));
END ENTITY;
ARCHITECTURE Rtl OF Shift_Core IS
BEGIN
  D_Out <= STD_LOGIC_VECTOR(ROTATE_LEFT(UNSIGNED(D_In), TO_INTEGER(UNSIGNED(Amt))));
END ARCHITECTURE;
