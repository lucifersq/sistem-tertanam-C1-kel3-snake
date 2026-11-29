-- =============================================================================
-- cycle_timer.vhd -- Periferal timer: penghitung siklus clock 32 bit
--
--   * Naik 1 setiap siklus clock (25 MHz -> 1 hitungan = 40 ns).
--   * Dibaca CPU lewat MMIO 0x2000_0020 (lihat soc.vhd).
--   * Tulis apa saja ke 0x2000_0020 -> 'clr' aktif 1 siklus -> hitungan kembali 0.
--   * Reset sistem juga mengosongkan hitungan.
--   * Meluap (wrap) setiap 2^32 siklus = 171,8 detik pada 25 MHz.
--
-- Generic W dapat dikecilkan (mis. 4) agar testbench bisa menguji luapan.
-- =============================================================================
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity cycle_timer is
  generic (W : positive := 32);
  port (
    clk   : in  std_logic;
    rst   : in  std_logic;
    clr   : in  std_logic;                          -- 1 siklus: nolkan hitungan
    count : out std_logic_vector(W - 1 downto 0)
  );
end entity cycle_timer;

architecture rtl of cycle_timer is
  signal cnt : unsigned(W - 1 downto 0) := (others => '0');
begin
  process (clk)
  begin
    if rising_edge(clk) then
      if rst = '1' or clr = '1' then
        cnt <= (others => '0');
      else
        cnt <= cnt + 1;
      end if;
    end if;
  end process;

  count <= std_logic_vector(cnt);
end architecture rtl;
