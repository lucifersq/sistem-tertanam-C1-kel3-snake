/*
 * timer_test.c -- Uji periferal timer siklus (MMIO 0x2000_0020)
 *
 * Membuktikan bahwa timer menghitung 1 per siklus clock dengan membandingkan
 * pengukuran terhadap model waktu inti (ALU/branch/store = 2 siklus, load = 3):
 *
 *   T1  loop ALU : tiap iterasi addi(2) + bne(2)           = 4 siklus
 *   T2  loop LOAD: tiap iterasi lw(3) + addi(2) + bne(2)   = 7 siklus
 *   T3  cycle_reset() benar-benar menolkan hitungan
 *   T4  satu frame VGA = 800 x 525 = 420.000 siklus (60 Hz pada 25 MHz)
 *
 * Selisih dua pengukuran (N=300 dikurangi N=100) membatalkan overhead
 * pemanggilan cycle_count(), sehingga hasilnya harus tepat.
 * Hasil: 7-segment menampilkan jumlah uji lulus (harus 4); layar menampilkan
 * angka terukur dan OK/GAGAL. Khusus RISC-V (memakai instruksi asm).
 */
#include "hal.h"

#ifdef __riscv
static volatile uint32_t mem_word = 5;

/* tiap iterasi: addi (2 siklus) + bne diambil (2 siklus) = 4 siklus */
static __attribute__((noinline)) uint32_t alu_loop(uint32_t n)
{
    uint32_t t0, t1;
    t0 = cycle_count();
    __asm__ volatile ("1: addi %0, %0, -1\n\tbne %0, zero, 1b" : "+r"(n));
    t1 = cycle_count();
    return t1 - t0;
}

/* tiap iterasi: lw (3) + addi (2) + bne diambil (2) = 7 siklus */
static __attribute__((noinline)) uint32_t load_loop(uint32_t n)
{
    uint32_t t0, t1;
    t0 = cycle_count();
    __asm__ volatile ("1: lw t1, 0(%1)\n\taddi %0, %0, -1\n\tbne %0, zero, 1b"
                      : "+r"(n) : "r"(&mem_word) : "t1", "memory");
    t1 = cycle_count();
    return t1 - t0;
}
#endif

static int line = 12;

static void report(const char *name, uint32_t got, uint32_t expect, int ok)
{
    fb_text(4, line, name, COLOR_WHITE);
    fb_text(4, line + 7, "TERUKUR", COLOR_GRAY);
    fb_number(40, line + 7, (int)got, COLOR_YELLOW);
    fb_text(80, line + 7, "HARAP", COLOR_GRAY);
    fb_number(108, line + 7, (int)expect, COLOR_CYAN);
    fb_text(134, line, ok ? "OK" : "GAGAL", ok ? COLOR_GREEN : COLOR_RED);
    line += 20;
}

int main(void)
{
    int pass = 0;
    uint32_t a, b, c0, c1;
    hal_init();
    fb_clear(COLOR_BLACK);
    fb_text(4, 0, "UJI TIMER SIKLUS 0X20000020", COLOR_WHITE);

#ifdef __riscv
    /* T1 */
    a = alu_loop(100); b = alu_loop(300);
    pass += (b - a == 800);
    report("T1 LOOP ALU 4 SIKLUS/ITER", b - a, 800, b - a == 800);

    /* T2 */
    a = load_loop(100); b = load_loop(300);
    pass += (b - a == 1400);
    report("T2 LOOP LOAD 7 SIKLUS/ITER", b - a, 1400, b - a == 1400);

    /* T3: cycle_reset() -> pembacaan berikutnya kecil (hanya overhead panggilan) */
    cycle_reset();
    a = cycle_count();
    pass += (a < 40);
    report("T3 SETELAH CYCLE_RESET", a, 0, a < 40);

    /* T4: jarak dua vsync = satu frame penuh = 420.000 siklus */
    wait_vsync();
    c0 = cycle_count();
    wait_vsync();
    c1 = cycle_count();
    pass += (c1 - c0 >= 419900 && c1 - c0 <= 420100);
    report("T4 SATU FRAME VGA", c1 - c0, 420000, c1 - c0 >= 419900 && c1 - c0 <= 420100);
#else
    (void)a; (void)b; (void)c0; (void)c1;
    fb_text(4, 30, "KHUSUS RISC-V (BOARD / SIMULASI)", COLOR_YELLOW);
#endif

    seg7_hex((uint16_t)pass);                 /* harus 4 bila semua lulus */
    fb_text(4, line, pass == 4 ? "SEMUA LULUS" : "ADA YANG GAGAL",
            pass == 4 ? COLOR_GREEN : COLOR_RED);
    for (;;) wait_vsync();
}
