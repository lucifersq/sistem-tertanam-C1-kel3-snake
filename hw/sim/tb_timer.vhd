-- =============================================================================
-- tb_timer.vhd -- Testbench periferal timer (cycle_timer)
-- Jalankan:  make simtimer     (GHDL)  -- hasil: "SEMUA LULUS" bila benar
-- =============================================================================
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_timer is
end entity tb_timer;

architecture sim of tb_timer is
  constant TCLK : time := 40 ns;                    -- 25 MHz
  signal clk   : std_logic := '0';
  signal rst   : std_logic := '1';
  signal clr   : std_logic := '0';
  signal cnt32 : std_logic_vector(31 downto 0);
  signal cnt4  : std_logic_vector(3 downto 0);
  signal done  : boolean := false;
  signal fails : integer := 0;
begin
  clk <= not clk after TCLK / 2 when not done;

  dut32 : entity work.cycle_timer generic map (W => 32)
    port map (clk => clk, rst => rst, clr => clr, count => cnt32);
  dut4  : entity work.cycle_timer generic map (W => 4)
    port map (clk => clk, rst => rst, clr => clr, count => cnt4);

  stim : process
    variable nfail : integer := 0;
    procedure expect32(v : integer; msg : string) is
    begin
      if to_integer(unsigned(cnt32)) /= v then
        report "GAGAL: " & msg & " (diharapkan " & integer'image(v) &
               ", terbaca " & integer'image(to_integer(unsigned(cnt32))) & ")"
               severity error;
        nfail := nfail + 1;
      else
        report "ok   : " & msg severity note;
      end if;
    end procedure;
    procedure expect4(v : integer; msg : string) is
    begin
      if to_integer(unsigned(cnt4)) /= v then
        report "GAGAL: " & msg & " (diharapkan " & integer'image(v) &
               ", terbaca " & integer'image(to_integer(unsigned(cnt4))) & ")"
               severity error;
        nfail := nfail + 1;
      else
        report "ok   : " & msg severity note;
      end if;
    end procedure;
    procedure clocks(n : integer) is
    begin
      for i in 1 to n loop wait until rising_edge(clk); end loop;
      wait for 1 ns;                                 -- biarkan sinyal settle
    end procedure;
  begin
    -- 1. reset menahan hitungan di 0
    clocks(5);
    expect32(0, "selama reset hitungan tetap 0");
    -- 2. lepas reset, hitung 10 siklus
    wait until rising_edge(clk); rst <= '0'; wait for 1 ns;
    clocks(10);
    expect32(10, "10 siklus clock -> hitungan 10");
    clocks(90);
    expect32(100, "100 siklus clock -> hitungan 100");
    -- 3. clr satu siklus: hitungan kembali 0 lalu lanjut
    clr <= '1'; clocks(1); clr <= '0';
    expect32(0, "tulis (clr) -> hitungan 0");
    clocks(7);
    expect32(7, "setelah clr, naik lagi 1 per siklus");
    -- 4. luapan: pencacah 4 bit melewati 15 -> 0
    clr <= '1'; clocks(1); clr <= '0';
    clocks(15);
    expect4(15, "W=4: setelah 15 siklus bernilai 15");
    clocks(1);
    expect4(0, "W=4: meluap 15 -> 0");
    clocks(3);
    expect4(3, "W=4: lanjut menghitung setelah luapan");
    -- 5. reset di tengah jalan
    rst <= '1'; clocks(2); rst <= '0'; wait for 1 ns;
    expect32(0, "reset di tengah jalan -> 0");
    -- 6. laju: 25 MHz -> 25.000 siklus = 1 ms
    clocks(25000);
    expect32(25000, "25000 siklus = 1 ms pada 25 MHz");

    if nfail = 0 then
      report "tb_timer: SEMUA LULUS" severity note;
    else
      report "tb_timer: ADA " & integer'image(nfail) & " YANG GAGAL" severity failure;
    end if;
    done <= true;
    wait;
  end process;
end architecture sim;
