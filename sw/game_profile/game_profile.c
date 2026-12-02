/*
 * game_profile.c -- Mengukur waktu game_update (dan input/draw) dengan timer siklus
 *
 * Memakai kode game.c apa adanya (di-include), lalu menjalankan permainan otomatis
 * (mode tembus, peta kosong, ENDLESS) selama PROFILE_FRAMES frame dan mencatat
 * jumlah siklus clock tiap fase di setiap frame:
 *
 *      c0 -> game_input -> c1 -> game_update -> c2 -> game_draw -> c3
 *
 * Frame "STEP" = frame saat ular bergerak (snake_step dipanggil); frame "IDLE" =
 * frame lain (hanya timer efek). Makanan sengaja diletakkan 2 sel di depan kepala
 * tiap 10 frame supaya jalur "makan + spawn" ikut terukur.
 * Hasil ditampilkan di layar dan 7-segment (siklus STEP terbesar, heksa).
 * Anggaran satu frame = 420.000 siklus (25 MHz, 60 Hz).
 *
 *   make rv APP=game_profile   -> Generate Bitstream -> Program (board)
 *   make pc APP=game_profile   -> di laptop angka hanya perkiraan waktu nyata
 */
#define main game_main_unused
#define GAME_PROFILE 1
#include "../game/game.c"
#undef main

#ifndef PROFILE_FRAMES
#define PROFILE_FRAMES 25
#endif
#define FRAME_BUDGET 420000u

static uint32_t mx(uint32_t a, uint32_t b) { return a > b ? a : b; }

static void row(int y, const char *name, uint32_t v1, uint32_t v2, int two)
{
    fb_text(4, y, name, COLOR_WHITE);
    fb_number(78, y, (int)v1, COLOR_YELLOW);
    if (two) fb_number(120, y, (int)v2, COLOR_CYAN);
}

int main(void)
{
    uint32_t in_max = 0, idle_max = 0, step_max = 0, step_sum = 0, steps = 0;
    uint32_t draw_max = 0, frame_max = 0, draw_first = 0, c0, c1, c2, c3;
    int f;

    hal_init();
    game_init(&G);
    G.optWrap = 1; G.optMap = 0; G.optEndless = 1;      /* tanpa dinding & rintangan */
    play_start(&G);

    for (f = 0; f < PROFILE_FRAMES; f++) {
        int h0;
        wait_vsync();
        if (f % 10 == 5 && G.state == ST_PLAY) {         /* makanan 2 sel di depan kepala */
            snake_t *s = &G.sn[0];
            int hi = (s->head - 1 + SNAKE_MAX) % SNAKE_MAX;
            int fx = s->body[hi].x + 2 * s->dirX;
            int fy = s->body[hi].y + 2 * s->dirY;
            if (fx < 0)   fx += GW;
            if (fx >= GW) fx -= GW;
            if (fy < 0)   fy += GH;
            if (fy >= GH) fy -= GH;
            G.food.x = (unsigned char)fx; G.food.y = (unsigned char)fy; G.fruit = 0;
        }
        h0 = G.sn[0].head;
        c0 = cycle_count();
        game_input(&G);
        c1 = cycle_count();
        game_update(&G);
        c2 = cycle_count();
        game_draw(&G);
        c3 = cycle_count();

        if (f == 0) {                                    /* frame 0: gambar ulang seluruh arena (sekali) */
            draw_first = c3 - c2;
            continue;
        }
        in_max   = mx(in_max, c1 - c0);
        draw_max = mx(draw_max, c3 - c2);
        frame_max = mx(frame_max, c3 - c0);
        if (G.sn[0].head != h0) {                        /* frame STEP */
            uint32_t u = c2 - c1;
            step_max = mx(step_max, u); step_sum += u; steps++;
        } else {
            idle_max = mx(idle_max, c2 - c1);            /* frame IDLE */
        }
    }

    fb_clear(COLOR_BLACK);
    fb_text(4, 2, "PROFIL GAME SIKLUS CLOCK", COLOR_WHITE);
    fb_text(78, 12, "MAKS", COLOR_GRAY); fb_text(120, 12, "RATA2", COLOR_GRAY);
    row(22, "INPUT",        in_max, 0, 0);
    row(32, "UPDATE IDLE",  idle_max, 0, 0);
    row(42, "UPDATE STEP",  step_max, steps ? step_sum / steps : 0, 1);
    row(52, "DRAW",         draw_max, 0, 0);
    row(62, "FRAME TOTAL",  frame_max, 0, 0);
    row(72, "GAMBAR ARENA",  draw_first, 0, 0);          /* sekali saat mulai/pindah layar */
    fb_text(4, 84, "ANGGARAN FRAME", COLOR_WHITE);
    fb_number(78, 84, (int)FRAME_BUDGET, COLOR_CYAN);
    fb_text(4, 94, "PEMAKAIAN MAKS %", COLOR_WHITE);
    fb_number(78, 94, (int)(frame_max * 100u / FRAME_BUDGET), COLOR_GREEN);
    fb_text(4, 104, "FRAME DIUKUR", COLOR_WHITE);
    fb_number(78, 104, PROFILE_FRAMES - 1, COLOR_WHITE);
    fb_text(104, 104, "STEP", COLOR_WHITE);
    fb_number(124, 104, (int)steps, COLOR_WHITE);
    seg7_hex((uint16_t)(step_max > 0xFFFF ? 0xFFFF : step_max));
    for (;;) wait_vsync();
}