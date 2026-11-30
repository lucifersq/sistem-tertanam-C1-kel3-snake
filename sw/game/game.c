/* =====================================================================
   SNAKE DELUXE — Proyek Akhir Sistem Tertanam
   Game 2D pada prosesor RISC-V RV32I di FPGA Basys 3
   Framebuffer 160x120 piksel (RGB332), monitor VGA 640x480 @ 60 FPS.

   Cara pakai : salin berkas ini ke sw/game/game.c pada rv32-game-kit,
                lalu:  make pc APP=game   (uji di laptop, jendela SDL2)
                       make rv APP=game   (compile RISC-V -> bitstream)
                game.c hanya memakai fungsi hal.h + keys.h sehingga
                compile di kedua platform tanpa perubahan.

   FITUR WAJIB (jobsheet G.2):
     - 4 arah (panah + WASD), sinkron 60 FPS via wait_vsync()
     - Makanan acak dari rand16(), tidak pernah di badan/rintangan
       plus 4 JENIS BUAH diundi tiap spawn: APEL 10, JERUK 15,
       ANGGUR 20, LEMON 25 poin (warna menyesuaikan tema)
     - Ular memanjang saat makan, mati kena dinding/badan/rintangan
     - Skor di VGA dan 7-segment, GAME OVER + MENANG, ulang tanpa reset

   FITUR PENGEMBANGAN (jobsheet G.2 bonus + G.4):
     - Halaman muka, menu 5 baris, jeda (P), game over/menang, animasi
     - HIGH SCORE (BEST) bertahan selama board menyala, tampil di 7-seg
     - PAUSE & RESUME (tombol P)
     - 4 PETA arena: KOSONG, RINGAN, NORMAL, SULIT (rintangan makin susah)
     - 4 TEMA tampilan: KLASIK, GURUN, JEPANG, ARKTIK (palet + dekorasi)
     - POWER-UP sementara: G = skor ganda, H = hantu (tembus badan,
       rintangan & dinding), L = lambat; muncul acak, berkedip, kedaluwarsa
     - 2 PEMAIN: P1 = W/A/S/D, P2 = panah; skor di 7-seg (P1-P2)
     - SKIN ular dipilih di menu: 5 warna per pemain + AUTO (berubah
       otomatis tiap level kecepatan, perilaku lama tetap ada)
     - MUKA ular: mata putih 2 piksel mengikuti arah gerak (sangat murah)
     - Efek suara OPSIONAL untuk laptop (patch di sfx_opsional/);
       tanpa patch kode tetap compile, tanpa suara.

   Catatan pemrograman RV32I:
     - Tanpa perkalian: offset piksel pakai geser; modulo hanya di spawn
       (jarang) sehingga biaya pembagian perangkat lunak tidak terasa.
     - Tidak memakai fb_clear() per frame: objek dihapus di posisi lama.
     - fb_clear hanya sekali saat pindah layar (transisi state).
   ===================================================================== */

#include "hal.h"

#ifndef RGB
#define RGB(r, g, b) ((unsigned char)(((r) & 0xE0) | (((g) >> 3) & 0x1C) | ((b) >> 6)))
#endif

/* Efek suara opsional: terapkan patch di folder sfx_opsional/ lalu
   compile dengan -DGAME_SFX (tambahkan ke PC_CFLAGS/RV_CFLAGS di Makefile).
   Tanpa patch: sfx() menjadi kosong, kode tetap compile di kit. */
#ifdef GAME_SFX
void hal_sfx(int id);            /* disediakan oleh patch audio */
static void sfx(int id) { hal_sfx(id); }
#else
static void sfx(int id) { (void)id; }
#endif
enum { SFX_EAT = 0, SFX_POWER, SFX_DIE, SFX_SELECT, SFX_WIN };

/* ------------------------- konstanta game ------------------------- */
#define GW          40              /* lebar arena dalam sel              */
#define GH          28              /* tinggi arena dalam sel             */
#define CELL        4               /* ukuran sel dalam piksel            */
#define HUD_H       8               /* tinggi strip skor di atas          */
#define AY0         HUD_H           /* piksel-Y awal arena                */
#define SNAKE_MAX   64              /* panjang maksimum ular (ring buffer)*/
#define FOOD_PTS    10              /* poin buah APEL (jenis 0)           */
#define STAGE_MAX   5               /* jumlah tahap sampai MENANG         */
#define STAGE_PTS   50              /* poin per pemain untuk tiap tahap   */
#define T_BANNER    120             /* banner TAHAP N tampil 2 detik      */
#define SPEED_START 6               /* gerak tiap 6 frame di tahap 1      */
#define SPEED_MIN   2               /* gerak paling cepat (tahap 5)       */
#define PU_LIFETIME 480             /* power-up tampil 8 detik            */
#define T_GANDA     600             /* skor ganda selama 10 detik         */
#define T_HANTU     360             /* hantu selama 6 detik               */
#define T_LAMBAT    480             /* lambat selama 8 detik              */
#define PU_PROB     30              /* 30% peluang muncul tiap makan      */

#define NAMA_KELOMPOK "GROUP 3"      /* identitas kelompok di halaman muka */

/* --------------------------- tipe data ---------------------------- */
typedef struct { unsigned char x, y; } cell_t;
typedef struct { unsigned char bg, wall, obst, food, food2, text, gray, accent, deco; } theme_t;
typedef struct { unsigned char head, body; } skin_t;

typedef enum { ST_MENU, ST_SETUP, ST_PLAY, ST_PAUSE, ST_GAMEOVER, ST_WIN, ST_EXIT } state_t;
typedef enum { PU_NONE = 0, PU_GANDA, PU_HANTU, PU_LAMBAT } pu_t;

typedef struct {
    cell_t  body[SNAKE_MAX];  /* badan ular sebagai ring buffer koordinat */
    int     head;             /* indeks tulis berikutnya di ring buffer   */
    int     len;              /* panjang ular saat ini                    */
    int     dirX, dirY;       /* arah gerak TERAKHIR (sudah dijalankan)   */
    int     pdx, pdy, pend;   /* belokan tertunda, dipakai pada langkah berikut */
    int     grow;             /* sisa pertumbuhan yang menunggu           */
    int     alive;            /* 0 setelah mati (mode 2 pemain)           */
    int     score;
} snake_t;

typedef struct {
    state_t state;
    snake_t sn[2];
    int     numPlayers;       /* 1 atau 2                                 */
    int     winner;           /* -1 tak ada / 1P; 0 atau 1 = indeks pemenang */
    cell_t  food;
    int     fruit;            /* jenis buah makanan 0..3 (apel..lemon)    */
    pu_t    puKind;           /* jenis power-up yang sedang terlihat      */
    cell_t  puCell;
    int     puTimer;          /* sisa waktu tampil power-up (frame)       */
    int     gandaT, hantuT, lambatT;  /* sisa efek aktif (frame)          */
    int     best;
    int     foods;
    int     stage, stageBase; /* tahap 1..5; skor gabungan awal tahap     */
    int     bannerT;          /* sisa frame banner TAHAP N (0 = mati)     */
    int     moveEvery, moveTick, speedLvl;
    int     wrap;
    int     theme, map;       /* indeks TEMA dan PETA                     */
    int     menuRow, setupRow, endRow;  /* kursor menu, settings, game over */
    int     opt2P, optMap, optTheme, optWrap;
    int     optEndless, endless;  /* 0 = mode STAGE, 1 = ENDLESS (selesai di skor 99) */
    int     optSkin1, optSkin2; /* 0..4 warna tetap, 5 = AUTO (ikut level)  */
    int     menuDirty, setupDirty, exitDirty, hudDirty, pauseDirty, endDirty, sceneDirty;
} game_t;

/* --------------------------- tema warna ---------------------------- */
/* KLASIK : hitam-hijau. GURUN : pasir terang. JEPANG : sakura lembut.
   ARKTIK : biru es gelap. Semua lewat makro RGB(r,g,b) dari hal.h. */
static const theme_t THEMES[4] = {
    /* bg              wall             obst          food  food2 text  gray  accent deco */
    { 0x00,           0x92,            RGB(184,48,160), 0xE0, 0xA0, 0xFF, 0x92, 0x1F, 0x11 },  /* KLASIK */
    { RGB(224,176,96), RGB(120,64,8),  RGB(96,64,32),  0xE0, 0xA0, 0x00, RGB(96,72,40), RGB(64,112,16), RGB(96,64,32) },  /* GURUN */
    { RGB(248,216,232), RGB(96,48,72), RGB(184,64,96), RGB(200,32,64), RGB(150,16,48), 0x24, RGB(150,110,124), RGB(200,32,64), RGB(232,144,176) },  /* JEPANG */
    { RGB(16,32,56),  0x1F,            RGB(48,88,120), 0xF0, RGB(160,88,0), 0xFF, 0x6D, 0x1F, RGB(64,104,144) },  /* ARKTIK */
};
static const char *TEMA_NAMA[4] = { "CLASSIC", "DESERT", "JAPAN", "ARCTIC" };

/* Jenis buah makanan (diundi tiap spawn dari undian posisi: (fx+fy) & 3,
   tanpa panggilan rand16 tambahan). Nilai poin sama di semua tema;
   warna mengikuti tema agar selalu kontras dengan latar. */
static const unsigned char BUAH_PTS[4] = { FOOD_PTS, 15, 20, 25 };
static const unsigned char BUAH_WARNA[4][4] = {
    /* apel  jeruk anggur lemon  */
    { 0xE0,  0xF0,  0xE3,  0xFC },   /* KLASIK, latar hitam           */
    { 0xE0,  0xA8,  0xE3,  0xB4 },   /* GURUN,  latar pasir terang    */
    { 0xCD,  0xC8,  0x75,  0xB0 },   /* JEPANG, latar sakura          */
    { 0xE0,  0xF0,  0xE3,  0xFC },   /* ARKTIK, latar gelap           */
};

/* ------------------------- peta / rintangan ------------------------ */
/* (kolom, baris, lebar, tinggi) dalam sel. Baris start ular y=7, y=14
   dan y=21 selalu kosong agar start 1P/2P selalu aman. */
static const unsigned char MAP_RECTS[4][9][4] = {
    { {0,0,0,0} },                                                    /* KOSONG */
    { {8,6,4,1}, {28,6,4,1}, {8,20,4,1}, {28,20,4,1} },               /* RINGAN */
    { {8,6,4,1}, {28,6,4,1}, {8,20,4,1}, {28,20,4,1}, {17,12,6,2} },  /* NORMAL */
    { {5,6,4,1}, {31,6,4,1}, {5,20,4,1}, {31,20,4,1}, {17,12,6,2},    /* SULIT  */
      {9,3,1,4}, {30,3,1,4}, {15,22,2,3}, {23,22,2,3} },
};
static const int MAP_N[4] = { 0, 4, 5, 9 };
static const char *PETA_NAMA[4] = { "EMPTY", "LIGHT", "NORMAL", "HARD" };

/* Nama tahap untuk banner pindah tahap (tanpa sprintf di board) */
static const char *TAHAP_TEKS[STAGE_MAX] = {
    "STAGE 1", "STAGE 2", "STAGE 3", "STAGE 4", "STAGE 5"
};

/* --------------------- skin ular per level ------------------------- */
/* Naik level kecepatan membuka warna baru (1P). */
static const skin_t SKIN[5] = {
    { 0x1C, 0x0C },                    /* L1 hijau      */
    { 0x1F, 0x03 },                    /* L2 biru es    */
    { 0xF0, RGB(128,80,0) },           /* L3 oranye     */
    { 0xE3, RGB(128,0,64) },           /* L4 magenta    */
    { 0xFC, RGB(192,144,0) },          /* L5 emas       */
};
static const char *SKIN_NAMA[6] = { "GREEN", "BLUE", "ORANGE", "MAGENTA", "GOLD", "AUTO" };

/* Ikon apel 8x8 untuk halaman muka, 1 bit per piksel (MSB = piksel kiri) */
static const unsigned char SPR_APPLE[8] = {
    0x18, 0x18, 0x3C, 0x7E, 0x7E, 0x7E, 0x3C, 0x18
};

/* Dekorasi latar per tema: satu piksel di sel tetap. Digambar sekali
   saat pindah ke layar permainan (bukan tiap frame). */
static const cell_t DECO_PTS[8] = {
    {3,3}, {36,3}, {3,25}, {36,25}, {19,10}, {19,17}, {13,2}, {26,25}
};

/* ------------------------- helper gambar -------------------------- */
static game_t G;                     /* satu instans game (diakses helper) */

static void draw_cell(int gx, int gy, unsigned char c) {
    fb_rect(gx << 2, AY0 + (gy << 2), CELL, CELL, c);
}

static const theme_t *TH(void) { return &THEMES[G.theme]; }

static int obst_hit(int gx, int gy) {
    int i;
    const unsigned char (*R)[4] = MAP_RECTS[G.map];
    for (i = 0; i < MAP_N[G.map]; i++) {
        int ox = R[i][0], oy = R[i][1];
        if (gx >= ox && gx < ox + R[i][2] && gy >= oy && gy < oy + R[i][3]) return 1;
    }
    return 0;
}

static int on_snake(const game_t *g, int gx, int gy) {
    int s, k;
    for (s = 0; s < g->numPlayers; s++) {
        const snake_t *sn = &g->sn[s];
        if (!sn->alive) continue;          /* sel ular mati dianggap bebas */
        for (k = 0; k < sn->len; k++) {
            int idx = (sn->head - 1 - k + SNAKE_MAX) % SNAKE_MAX;
            if (sn->body[idx].x == gx && sn->body[idx].y == gy) return 1;
        }
    }
    return 0;
}

/* Sel bebas untuk makanan/power-up: bukan badan, rintangan, PU, atau
   posisi makanan yang sedang tampil */
static int cell_free(const game_t *g, int gx, int gy) {
    if (g->puKind != PU_NONE && g->puTimer > 0 &&
        g->puCell.x == gx && g->puCell.y == gy) return 0;
    if (g->food.x == gx && g->food.y == gy && g->state == ST_PLAY) return 0;
    if (obst_hit(gx, gy)) return 0;
    return !on_snake(g, gx, gy);
}

static int xmin_of(const game_t *g) { return g->wrap ? 0 : 1; }
static int xmax_of(const game_t *g) { return g->wrap ? GW - 1 : GW - 2; }
static int ymin_of(const game_t *g) { return g->wrap ? 0 : 1; }
static int ymax_of(const game_t *g) { return g->wrap ? GH - 1 : GH - 2; }

/* Teks terpusat horizontal di layar 160 piksel */
static void text_center(int y, const char *s, unsigned char c, int skala) {
    fb_text_big((160 - fb_text_width(s, skala)) / 2, y, s, c, skala);
}

/* Penanda baris menu: chevron dari piksel (tak tergantung glyph font) */
static void draw_marker(int x, int y, unsigned char c) {
    fb_pixel(x, y, c);
    fb_pixel(x + 1, y + 1, c);
    fb_pixel(x + 2, y + 2, c);
    fb_pixel(x + 1, y + 3, c);
    fb_pixel(x, y + 4, c);
}

/* Muka ular: 2 piksel mata putih sesuai arah. Murah: 2 fb_pixel/gerak. */
static void draw_face(int gx, int gy, int dirX, int dirY) {
    int px = gx << 2, py = AY0 + (gy << 2);
    if (dirX > 0)      { fb_pixel(px + 2, py + 1, 0xFF); fb_pixel(px + 2, py + 2, 0xFF); }
    else if (dirX < 0) { fb_pixel(px + 1, py + 1, 0xFF); fb_pixel(px + 1, py + 2, 0xFF); }
    else if (dirY < 0) { fb_pixel(px + 1, py + 1, 0xFF); fb_pixel(px + 2, py + 1, 0xFF); }
    else               { fb_pixel(px + 1, py + 2, 0xFF); fb_pixel(px + 2, py + 2, 0xFF); }
}

/* Warna kepala/badan ular si (skin per level di 1P; warna tetap di 2P).
   Mode hantu: seluruh ular abu-abu agar jelas sedang tembus. */
static void snake_color(int si, unsigned char *head, unsigned char *body) {
    int idx;
    if (G.numPlayers == 2) idx = (si == 0) ? G.optSkin1 : G.optSkin2;
    else                   idx = G.optSkin1;
    if (idx == 5) idx = G.speedLvl;          /* AUTO: warna ikut level     */
    *head = SKIN[idx].head;
    *body = SKIN[idx].body;
    if (G.hantuT > 0) { *head = TH()->gray; *body = TH()->gray; }
}

/* ----------------------------- HUD -------------------------------- */
static void pu_letter(int px, int py, pu_t k);  /* huruf power-up 3x4; definisi
                                                   sebelum spawn_food_and_power */
static void hud_draw(const game_t *g) {
    const theme_t *t = TH();
    fb_rect(0, 0, 160, HUD_H, t->bg);
    if (g->numPlayers == 2) {
        unsigned char c1, b1, c2, b2;
        snake_color(0, &c1, &b1); snake_color(1, &c2, &b2);
        fb_text(2, 1, "P1", t->text);  fb_number(14, 1, g->sn[0].score, c1);
        fb_text(34, 1, "P2", t->text); fb_number(46, 1, g->sn[1].score, c2);
        fb_text(66, 1, "LV", t->text); fb_number(78, 1, g->speedLvl + 1, t->text);
    } else {
        fb_text(2, 1, "SCORE", t->text);
        fb_number(26, 1, g->sn[0].score, t->food);
        fb_text(52, 1, "BEST", t->accent);
        fb_number(76, 1, g->best, t->accent);
        fb_text(102, 1, "LV", t->text);
        fb_number(114, 1, g->speedLvl + 1, t->text);
    }
    /* indikator efek aktif (tampil selama HUD digambar ulang) */
    {
        int x = 124;
        if (g->gandaT > 0)  { fb_text(x, 1, "x2", t->accent); x += 10; }
        if (g->hantuT > 0)  { fb_text(x, 1, "GH", t->accent); x += 10; }
        if (g->lambatT > 0) { fb_text(x, 1, "SL", t->accent); }
    }
}

/* ------------------------- layar menu ----------------------------- */
#define MENU_ROWS 3                  /* PLAY / SETTINGS / EXIT            */
#define SETUP_ROWS 7                 /* baris opsi di layar SETTINGS      */
static void menu_row_draw(const game_t *g, int row) {
    int y = 44 + row * 14;
    const theme_t *t = TH();
    const char *lab = row == 0 ? "PLAY" : (row == 1 ? "SETTINGS" : "EXIT");
    int w = fb_text_width(lab, 1);
    fb_rect(30, y - 1, 100, 9, t->bg);          /* hapus baris lama */
    fb_text((160 - w) >> 1, y, lab, row == g->menuRow ? t->accent : t->text);
    if (row == g->menuRow) draw_marker(((160 - w) >> 1) - 9, y, t->accent);
}

static void setup_row_draw(const game_t *g, int row) {
    int y = 31 + row * 9;
    const theme_t *t = TH();
    fb_rect(10, y - 1, 140, 9, t->bg);          /* hapus baris lama */
    fb_text(26, y, row == 0 ? "PLAYERS" : (row == 1 ? "MODE" :
            row == 2 ? "MAP" : (row == 3 ? "THEME" :
            (row == 4 ? "WALL" : (row == 5 ? "SKIN P1" : "SKIN P2")))),
            row == g->setupRow ? t->accent : t->text);
    if (row == 0) fb_text(86, y, g->opt2P ? "2 PLAYERS" : "1 PLAYER", t->food);
    if (row == 1) fb_text(86, y, g->optEndless ? "ENDLESS" : "STAGE", t->food);
    if (row == 2) fb_text(86, y, PETA_NAMA[g->optMap], t->food);
    if (row == 3) fb_text(86, y, TEMA_NAMA[g->optTheme], t->food);
    if (row == 4) fb_text(86, y, g->optWrap ? "WRAP" : "SOLID", t->food);
    if (row == 5) fb_text(86, y, SKIN_NAMA[g->optSkin1], t->food);
    if (row == 6) fb_text(86, y, SKIN_NAMA[g->optSkin2], t->food);
    if (row == g->setupRow) draw_marker(16, y, t->accent);
}

static void menu_screen_draw(const game_t *g) {
    const theme_t *t = TH();
    int tw = fb_text_width("SNAKE", 4);
    int tx = (160 - tw) / 2;
    fb_clear(t->bg);
    fb_sprite(tx - 14, 6, SPR_APPLE, 8, 8, t->food);
    fb_sprite(tx + tw + 6, 6, SPR_APPLE, 8, 8, t->food);
    fb_text_big(tx, 4, "SNAKE", t->wall, 4);
    text_center(27, NAMA_KELOMPOK, t->gray, 1);
    { int r; for (r = 0; r < MENU_ROWS; r++) menu_row_draw(g, r); }
    text_center(104, "MAP - THEME - SKINS IN SETTINGS", t->accent, 1);
}

static void setup_screen_draw(const game_t *g) {
    const theme_t *t = TH();
    int tw = fb_text_width("SETTINGS", 2);
    fb_clear(t->bg);
    fb_text_big((160 - tw) / 2, 4, "SETTINGS", t->wall, 2);
    text_center(18, NAMA_KELOMPOK, t->gray, 1);
    { int r; for (r = 0; r < SETUP_ROWS; r++) setup_row_draw(g, r); }
}

static void exit_screen_draw(void) {
    const theme_t *t = TH();
    int tw = fb_text_width("BYE!", 3);
    fb_clear(t->bg);
    fb_text_big((160 - tw) / 2, 18, "BYE!", t->wall, 3);
    text_center(52, "THANKS FOR PLAYING", t->text, 1);
    text_center(64, NAMA_KELOMPOK, t->gray, 1);
    /* PRESS ANY KEY berkedip: digambar dari game_draw */
}

/* ------------------------ layar permainan ------------------------- */
static void scene_screen_draw(const game_t *g) {
    const theme_t *t = TH();
    int k, s, i;
    fb_clear(t->bg);
    hud_draw(g);
    for (i = 0; i < 8; i++)                     /* dekorasi tema (sekali) */
        fb_pixel((DECO_PTS[i].x << 2) + 1, AY0 + (DECO_PTS[i].y << 2) + 1, t->deco);
    if (!g->wrap) {                             /* tembok = sel pinggir penuh (tabrakan pas) */
        fb_rect(0, AY0, 160, CELL, t->wall);
        fb_rect(0, AY0 + (GH - 1) * CELL, 160, CELL, t->wall);
        fb_rect(0, AY0, CELL, GH * CELL, t->wall);
        fb_rect((GW - 1) * CELL, AY0, CELL, GH * CELL, t->wall);
    }
    for (i = 0; i < MAP_N[g->map]; i++) {
        int r, c;
        const unsigned char *rc = MAP_RECTS[g->map][i];
        for (r = 0; r < rc[3]; r++)
            for (c = 0; c < rc[2]; c++)
                draw_cell(rc[0] + c, rc[1] + r, t->obst);
    }
    for (s = 0; s < g->numPlayers; s++) {
        const snake_t *sn = &g->sn[s];
        unsigned char hc, bc;
        if (!sn->alive) continue;      /* ular mati jangan dibangkitkan saat redraw */
        snake_color(s, &hc, &bc);
        for (k = 0; k < sn->len; k++) {
            int idx = (sn->head - 1 - k + SNAKE_MAX) % SNAKE_MAX;
            draw_cell(sn->body[idx].x, sn->body[idx].y, k == 0 ? hc : bc);
        }
        draw_face(sn->body[(sn->head - 1 + SNAKE_MAX) % SNAKE_MAX].x,
                  sn->body[(sn->head - 1 + SNAKE_MAX) % SNAKE_MAX].y,
                  sn->dirX, sn->dirY);
    }
    draw_cell(g->food.x, g->food.y, BUAH_WARNA[g->theme][g->fruit]);
    if (g->puKind != PU_NONE && g->puTimer > 0) {
        draw_cell(g->puCell.x, g->puCell.y, t->accent);
        pu_letter(g->puCell.x << 2, AY0 + (g->puCell.y << 2), g->puKind);
    }
}

static void pause_screen_draw(void) {
    const theme_t *t = TH();
    fb_rect(40, 32, 80, 56, t->bg);
    fb_frame(40, 32, 80, 56, t->wall);
    text_center(40, "PAUSED", t->text, 3);
    text_center(70, "P:RESUME  ESC:MENU", t->gray, 1);
}

static void end_screen_draw(const game_t *g) {
    const theme_t *t = TH();
    int win = (g->state == ST_WIN);
    unsigned char tc = win ? SKIN[0].head : t->food;
    hud_draw(g);                             /* segarkan HUD agar tidak nyantol */
    fb_rect(28, 22, 104, 76, t->bg);         /* panel 104x76, cukup untuk 5 baris */
    fb_frame(28, 22, 104, 76, tc);
    if (g->numPlayers == 2) {
        unsigned char c1, b1, c2, b2;        /* skor memakai warna skin */
        text_center(28, win ? (g->winner == 0 ? "P1 WINS" :
                               (g->winner == 1 ? "P2 WINS" : "DRAW")) : "GAME OVER", tc, 2);
        snake_color(0, &c1, &b1); snake_color(1, &c2, &b2);
        fb_text(46, 48, "P1 :", t->text); fb_number(78, 48, g->sn[0].score, c1);
        fb_text(46, 58, "P2 :", t->text); fb_number(78, 58, g->sn[1].score, c2);
    } else {
        text_center(28, win ? "YOU WIN" : "GAME OVER", tc, 2);
        fb_text(46, 48, "SCORE :", t->text); fb_number(82, 48, g->sn[0].score, t->text);
        fb_text(46, 58, "BEST :", t->accent); fb_number(82, 58, g->best, t->accent);
    }
    {   int r;                               /* pilihan di panel akhir (rata tengah) */
        for (r = 0; r < 2; r++) {
            const char *lab = r == 0 ? "PLAY AGAIN" : "MAIN MENU";
            int y = 74 + r * 10;
            int w = fb_text_width(lab, 1);
            text_center(y, lab, r == g->endRow ? t->accent : t->text, 1);
            if (r == g->endRow) draw_marker(((160 - w) >> 1) - 9, y, t->accent);
        }
    }
}

/* --------------------------- logika ular -------------------------- */
static void spawn_food_and_power(game_t *g);   /* dipakai di snake_step */
static void stage_advance(game_t *g);          /* dipakai di snake_step */

static void snake_die(game_t *g, int si) {
    snake_t *sn = &g->sn[si];
    int k;
    sn->alive = 0;
    sfx(SFX_DIE);
    for (k = 0; k < sn->len; k++) {          /* hapus badan dari layar */
        int idx = (sn->head - 1 - k + SNAKE_MAX) % SNAKE_MAX;
        draw_cell(sn->body[idx].x, sn->body[idx].y, TH()->bg);
    }
    if (g->numPlayers == 1) {
        if (sn->score > g->best) g->best = sn->score;
        g->state = ST_GAMEOVER;
        g->winner = -1;
        g->endRow = 0;
        g->endDirty = 1;
        score_show(sn->score > 99 ? 99 : sn->score, g->best > 99 ? 99 : g->best);
    } else {
        score_show(g->sn[0].score > 99 ? 99 : g->sn[0].score,
                   g->sn[1].score > 99 ? 99 : g->sn[1].score);
        if (!g->sn[0].alive && !g->sn[1].alive) {
            g->state = ST_GAMEOVER;
            g->winner = g->sn[0].score > g->sn[1].score ? 0 :
                        (g->sn[1].score > g->sn[0].score ? 1 : -1);
            g->endRow = 0;
            g->endDirty = 1;
        }
    }
}

/* Satu langkah ular si: hitung kepala baru, uji tabrakan, geser ring
   buffer, hapus ekor lama dan gambar kepala baru (incremental redraw). */
static void snake_step(game_t *g, int si) {
    snake_t *sn = &g->sn[si];
    const theme_t *t = TH();
    int nx, ny;
    int k, tailIdx, ate, puGot;
    cell_t oldTail, oldHead;
    unsigned char hc, bc;

    snake_color(si, &hc, &bc);

    if (sn->pend) {                          /* terapkan belokan tertunda   */
        sn->dirX = sn->pdx; sn->dirY = sn->pdy; sn->pend = 0;
    }
    nx = sn->body[(sn->head - 1 + SNAKE_MAX) % SNAKE_MAX].x + sn->dirX;
    ny = sn->body[(sn->head - 1 + SNAKE_MAX) % SNAKE_MAX].y + sn->dirY;

    /* 1. dinding: mode hantu menembus (wrap); mode tembus juga wrap */
    if (g->wrap || g->hantuT > 0) {
        if (nx < 0) nx = GW - 1; else if (nx >= GW) nx = 0;
        if (ny < 0) ny = GH - 1; else if (ny >= GH) ny = 0;
    } else if (nx < 1 || nx > GW - 2 || ny < 1 || ny > GH - 2) {
        snake_die(g, si); return;
    }

    /* 2. rintangan dan badan (diabaikan selama mode hantu) */
    if (g->hantuT == 0) {
        if (g->map != 0 && obst_hit(nx, ny)) { snake_die(g, si); return; }
        for (k = 0; k < sn->len; k++) {      /* badan sendiri: ekor boleh */
            int idx = (sn->head - 1 - k + SNAKE_MAX) % SNAKE_MAX;
            if (k == sn->len - 1 && sn->grow == 0) continue;
            if (sn->body[idx].x == nx && sn->body[idx].y == ny) { snake_die(g, si); return; }
        }
        {
            int j;
            for (j = 0; j < g->numPlayers; j++) {    /* badan ular lain */
                const snake_t *os = &g->sn[j];
                if (j == si || !os->alive) continue;
                for (k = 0; k < os->len; k++) {
                    int idx = (os->head - 1 - k + SNAKE_MAX) % SNAKE_MAX;
                    if (os->body[idx].x == nx && os->body[idx].y == ny) { snake_die(g, si); return; }
                }
            }
        }
    }

    /* 3. geser ring buffer: tulis kepala baru, hapus ekor lama */
    tailIdx = (sn->head - sn->len + SNAKE_MAX) % SNAKE_MAX;
    oldTail = sn->body[tailIdx];
    oldHead = sn->body[(sn->head - 1 + SNAKE_MAX) % SNAKE_MAX];
    sn->body[sn->head].x = (unsigned char)nx;
    sn->body[sn->head].y = (unsigned char)ny;
    sn->head = (sn->head + 1) % SNAKE_MAX;
    ate = (nx == g->food.x && ny == g->food.y);
    puGot = (g->puKind != PU_NONE && g->puTimer > 0 &&
             nx == g->puCell.x && ny == g->puCell.y);

    if (sn->grow > 0) {
        if (sn->len < SNAKE_MAX) sn->len++;  /* tumbuh: ekor dipertahankan */
        sn->grow--;
    } else {
        draw_cell(oldTail.x, oldTail.y, t->bg);      /* hapus ekor lama */
    }
    draw_cell(oldHead.x, oldHead.y, bc);             /* kepala jadi badan */
    draw_cell(nx, ny, hc);                           /* kepala baru       */
    draw_face(nx, ny, sn->dirX, sn->dirY);           /* mata ular         */

    /* 4. power-up diambil: aktifkan efek sementara */
    if (puGot) {
        if (g->puKind == PU_GANDA)  g->gandaT  = T_GANDA;
        if (g->puKind == PU_HANTU)  g->hantuT  = T_HANTU;
        if (g->puKind == PU_LAMBAT) g->lambatT = T_LAMBAT;
        g->puKind = PU_NONE;
        g->puTimer = 0;
        g->hudDirty = 1;
        sfx(SFX_POWER);
    }

    /* 5. makan: skor, tumbuh, kecepatan, makanan baru */
    if (ate) {
        int pts = BUAH_PTS[g->fruit];        /* poin sesuai jenis buah    */
        if (g->gandaT > 0) pts += pts;       /* skor ganda, tanpa perkalian */
        sn->score += pts;
        g->foods++;
        sn->grow++;                      /* tumbuh 1 sel: ekor dipertahankan */
        sfx(SFX_EAT);
        if (g->numPlayers == 1 && sn->score > g->best) g->best = sn->score;
        g->hudDirty = 1;
        if (g->numPlayers == 2)
            score_show(g->sn[0].score > 99 ? 99 : g->sn[0].score,
                       g->sn[1].score > 99 ? 99 : g->sn[1].score);
        else
            score_show(sn->score > 99 ? 99 : sn->score, g->best > 99 ? 99 : g->best);
        {   /* tahap selesai bila skor gabungan mencapai target tahap     */
            int total = g->sn[0].score +
                        (g->numPlayers == 2 ? g->sn[1].score : 0);
            if (g->endless) {
                if (sn->score >= 99) {       /* ENDLESS: skor 99 = selesai (batas 7-segment) */
                    g->state = ST_WIN;
                    g->winner = (g->numPlayers == 2) ? si : -1;
                    g->endRow = 0;
                    g->endDirty = 1;
                    sfx(SFX_WIN);
                    return;
                }
                if (total - g->stageBase >= STAGE_PTS * g->numPlayers &&
                    g->speedLvl < STAGE_MAX - 1) {   /* naik level di tempat: tanpa reset/banner */
                    g->stageBase = total;
                    g->speedLvl++;
                    g->moveEvery = SPEED_START - g->speedLvl;
                    if (g->moveEvery < SPEED_MIN) g->moveEvery = SPEED_MIN;
                    led_set(1 << g->speedLvl);
                    g->hudDirty = 1;
                    sfx(SFX_POWER);
                }
            } else if (total - g->stageBase >= STAGE_PTS * g->numPlayers) {
                if (g->stage >= STAGE_MAX) { /* tahap 5 usai: MENANG       */
                    g->state = ST_WIN;
                    g->winner = (g->numPlayers == 2) ? si : -1;
                    g->endRow = 0;
                    g->endDirty = 1;
                    sfx(SFX_WIN);
                    return;
                }
                stage_advance(g);            /* peta & kecepatan baru      */
                return;
            }
        }
        spawn_food_and_power(g);             /* di bawah: makanan + power-up */
    }
}

/* Huruf power-up 3x4 piksel (G/H/L). Font teks 3x5 sengaja tidak dipakai:
   tingginya meluber satu baris ke sel di bawah dan meninggalkan piksel
   hantu karena baris itu tidak pernah dihapus. */
static const unsigned char PU_GLYPH[3][4] = {  /* bit 0..2 = kolom kiri-kanan */
    { 0x6, 0x1, 0x5, 0x6 },                    /* G = skor ganda              */
    { 0x5, 0x5, 0x7, 0x5 },                    /* H = hantu                   */
    { 0x1, 0x1, 0x1, 0x7 },                    /* L = lambat                  */
};
static void pu_letter(int px, int py, pu_t k) {
    const unsigned char *gl = PU_GLYPH[k == PU_GANDA ? 0 : (k == PU_HANTU ? 1 : 2)];
    int r, c;
    for (r = 0; r < 4; r++)
        for (c = 0; c < 3; c++)
            if (gl[r] & (1 << c)) fb_pixel(px + c, py + r, 0xFF);
}

/* Makanan baru di sel bebas; 30% peluang power-up muncul juga */
static void spawn_food_and_power(game_t *g) {
    const theme_t *t = TH();
    int t_, fx = -1, fy = -1;
    for (t_ = 0; t_ < 400; t_++) {
        fx = xmin_of(g) + rand16() % (xmax_of(g) - xmin_of(g) + 1);
        fy = ymin_of(g) + rand16() % (ymax_of(g) - ymin_of(g) + 1);
        if (cell_free(g, fx, fy)) break;
    }
    if (t_ == 400) {                         /* fallback: pindai sel bebas */
        for (fy = ymin_of(g); fy <= ymax_of(g); fy++)
            for (fx = xmin_of(g); fx <= xmax_of(g); fx++)
                if (cell_free(g, fx, fy)) goto found;
        g->state = ST_WIN;                   /* arena penuh: menang */
        g->endRow = 0;
        g->endDirty = 1;
        return;
    found: ;
    }
    g->food.x = (unsigned char)fx;
    g->food.y = (unsigned char)fy;
    g->fruit = (fx + fy) & 3;                /* jenis buah dari undian posisi */
    draw_cell(fx, fy, BUAH_WARNA[g->theme][g->fruit]);
    /* power-up: muncul bila tidak ada yang tampil dan lewat undian */
    if (g->puKind == PU_NONE && g->puTimer == 0 && rand16() % 100 < PU_PROB) {
        for (t_ = 0; t_ < 400; t_++) {
            fx = xmin_of(g) + rand16() % (xmax_of(g) - xmin_of(g) + 1);
            fy = ymin_of(g) + rand16() % (ymax_of(g) - ymin_of(g) + 1);
            if (cell_free(g, fx, fy)) break;
        }
        if (t_ < 400) {
            g->puKind = (pu_t)(1 + rand16() % 3);   /* G, H, atau L */
            g->puCell.x = (unsigned char)fx;
            g->puCell.y = (unsigned char)fy;
            g->puTimer = PU_LIFETIME;
            draw_cell(fx, fy, t->accent);
            pu_letter(fx << 2, AY0 + (fy << 2), g->puKind);
        }
    }
}

/* ---------- pindah tahap: peta & kecepatan baru, posisi di-reset --- */

/* Posisi awal kedua ular. revive=1 saat mulai permainan; revive=0 saat
   pindah tahap agar ular yang sudah mati (mode 2P) tidak bangkit. Skor
   tidak disentuh di sini. */
static void snakes_reset(game_t *g, int revive) {
    snake_t *s1 = &g->sn[0], *s2 = &g->sn[1];
    int i;
    s1->head = 4; s1->len = 4; s1->grow = 0; s1->alive = 1;
    s1->dirX = 1; s1->dirY = 0; s1->pend = 0;
    for (i = 0; i < 4; i++) {
        s1->body[i].x = (unsigned char)(7 + i);
        s1->body[i].y = (unsigned char)(g->opt2P ? 7 : 14);
    }
    s2->head = 4; s2->len = 4; s2->grow = 0;
    s2->alive = g->opt2P ? (revive ? 1 : s2->alive) : 0;
    s2->dirX = -1; s2->dirY = 0; s2->pend = 0;
    for (i = 0; i < 4; i++) { s2->body[i].x = (unsigned char)(32 - i); s2->body[i].y = 21; }
}

/* Makanan pertama tahap: dipilih sebelum layar digambar */
static void initial_food(game_t *g) {
    int t_, fx = 20, fy = 4;
    for (t_ = 0; t_ < 400; t_++) {
        fx = xmin_of(g) + rand16() % (xmax_of(g) - xmin_of(g) + 1);
        fy = ymin_of(g) + rand16() % (ymax_of(g) - ymin_of(g) + 1);
        if (cell_free(g, fx, fy)) break;
    }
    g->food.x = (unsigned char)fx;
    g->food.y = (unsigned char)fy;
    g->fruit = (fx + fy) & 3;                /* jenis buah dari undian posisi */
}

/* Naik ke tahap berikutnya: peta berputar mulai dari pilihan menu,
   kecepatan naik satu tingkat, posisi ular di-reset, skor dan BEST
   tetap. Efek power-up tidak dibawa ke tahap baru. */
static void stage_advance(game_t *g) {
    g->stage++;
    g->map = (g->optMap + g->stage - 1) % 4;
    g->moveEvery = SPEED_START - (g->stage - 1);
    if (g->moveEvery < SPEED_MIN) g->moveEvery = SPEED_MIN;
    g->speedLvl = g->stage - 1;              /* skin AUTO + LED0..LED4      */
    led_set(1 << g->speedLvl);
    snakes_reset(g, 0);
    g->stageBase = g->sn[0].score + (g->numPlayers == 2 ? g->sn[1].score : 0);
    g->puKind = PU_NONE; g->puTimer = 0;
    g->gandaT = g->hantuT = g->lambatT = 0;
    g->bannerT = T_BANNER;
    g->sceneDirty = 1; g->hudDirty = 0;
    sfx(SFX_POWER);
    initial_food(g);
}

/* ---------------------------- mulai main -------------------------- */
static void play_start(game_t *g) {
    snake_t *s1 = &g->sn[0], *s2 = &g->sn[1];
    g->numPlayers = g->opt2P ? 2 : 1;
    g->wrap      = g->optWrap;
    g->theme     = g->optTheme;
    g->map       = g->optMap;
    g->state     = ST_PLAY;
    g->winner    = -1;
    g->foods     = 0;
    g->stage     = 1;
    g->endless   = g->optEndless;
    g->stageBase = 0;
    g->bannerT   = 0;
    g->moveEvery = SPEED_START;
    g->moveTick  = 0;
    g->speedLvl  = 0;
    g->gandaT = g->hantuT = g->lambatT = 0;
    g->puKind = PU_NONE; g->puTimer = 0;
    /* ular di-reset ke baris start (ring terisi ekor ke kepala, terbaru
       body[3]); skor mulai dari nol. */
    snakes_reset(g, 1);
    s1->score = 0; s2->score = 0;
    led_set(1);                              /* LED0 = tahap 1              */
    if (g->numPlayers == 2) score_show(0, 0);
    else                     score_show(0, g->best > 99 ? 99 : g->best);
    g->hudDirty = 0; g->sceneDirty = 1;      /* scene_screen_draw gambar semua */
    initial_food(g);
}

/* --------------------------- input game --------------------------- */
static void set_dir(game_t *g, int si, int dx, int dy) {
    snake_t *sn = &g->sn[si];
    if (!sn->alive) return;                  /* ular mati tak bisa diarahkan */
    /* tolak balikan 180 terhadap arah gerak TERAKHIR (bukan tombol terakhir),
       agar dua belokan cepat dalam satu langkah tidak menabrak leher sendiri */
    if (dx == -sn->dirX && dy == -sn->dirY) return;
    sn->pdx = dx; sn->pdy = dy; sn->pend = 1;
}

static void to_menu(game_t *g) {             /* kembali ke menu utama       */
    g->state = ST_MENU;
    g->menuRow = 0;
    g->menuDirty = 1;
    led_set(0);
    score_show(0, g->best > 99 ? 99 : g->best);
}

static void game_input(game_t *g) {
    if (g->state == ST_MENU) {
        int up   = key_pressed(KEY_UP)   || key_pressed(KEY_W);
        int down = key_pressed(KEY_DOWN) || key_pressed(KEY_S);
        int go   = key_pressed(KEY_ENTER)|| key_pressed(KEY_SPACE);
        if (up)   { g->menuRow = (g->menuRow + MENU_ROWS - 1) % MENU_ROWS; g->menuDirty = 1; }
        if (down) { g->menuRow = (g->menuRow + 1) % MENU_ROWS; g->menuDirty = 1; }
        if (go) {
            sfx(SFX_SELECT);
            if (g->menuRow == 0) { play_start(g); return; }          /* PLAY     */
            if (g->menuRow == 1) {                                   /* SETTINGS */
                g->state = ST_SETUP; g->setupRow = 0; g->setupDirty = 1; return;
            }
            g->state = ST_EXIT; g->exitDirty = 1; return;            /* EXIT     */
        }
        return;
    }
    if (g->state == ST_SETUP) {
        int up   = key_pressed(KEY_UP)   || key_pressed(KEY_W);
        int down = key_pressed(KEY_DOWN) || key_pressed(KEY_S);
        int tog  = key_pressed(KEY_LEFT) || key_pressed(KEY_RIGHT) ||
                   key_pressed(KEY_SPACE);
        if (up)   { g->setupRow = (g->setupRow + SETUP_ROWS - 1) % SETUP_ROWS; g->setupDirty = 1; }
        if (down) { g->setupRow = (g->setupRow + 1) % SETUP_ROWS; g->setupDirty = 1; }
        if (tog) {
            sfx(SFX_SELECT);
            if (g->setupRow == 0) { g->opt2P = !g->opt2P; g->setupDirty = 1; }
            if (g->setupRow == 1) { g->optEndless = !g->optEndless; g->setupDirty = 1; }
            if (g->setupRow == 2) { g->optMap = (g->optMap + 1) % 4; g->setupDirty = 1; }
            if (g->setupRow == 3) { g->optTheme = (g->optTheme + 1) % 4; g->setupDirty = 1; }
            if (g->setupRow == 4) { g->optWrap = !g->optWrap; g->setupDirty = 1; }
            if (g->setupRow == 5) { g->optSkin1 = (g->optSkin1 + 1) % 6; g->setupDirty = 1; }
            if (g->setupRow == 6) { g->optSkin2 = (g->optSkin2 + 1) % 6; g->setupDirty = 1; }
        }
        if (key_pressed(KEY_ENTER)) { sfx(SFX_SELECT); play_start(g); return; }  /* START */
        if (key_pressed(KEY_ESC) || key_pressed(KEY_P)) {
            g->state = ST_MENU; g->menuDirty = 1;                     /* BACK   */
        }
        return;
    }
    if (g->state == ST_EXIT) {
        if (key_pressed(KEY_UP)   || key_pressed(KEY_DOWN) || key_pressed(KEY_W) ||
            key_pressed(KEY_S)    || key_pressed(KEY_A)    || key_pressed(KEY_D) ||
            key_pressed(KEY_LEFT) || key_pressed(KEY_RIGHT)|| key_pressed(KEY_ENTER) ||
            key_pressed(KEY_SPACE)|| key_pressed(KEY_P)    || key_pressed(KEY_ESC)) {
            g->state = ST_MENU; g->menuDirty = 1;                     /* kembali */
        }
        return;
    }
    if (g->state == ST_PLAY) {
        if (key_pressed(KEY_ESC)) {          /* keluar ke menu kapan pun    */
            g->bannerT = 0;
            to_menu(g);
            return;
        }
        if (key_pressed(KEY_P)) { g->state = ST_PAUSE; g->pauseDirty = 1; return; }
        if (g->numPlayers == 1) {           /* 1P: WASD dan panah sama-sama */
            if (key_pressed(KEY_UP)    || key_pressed(KEY_W)) set_dir(g, 0,  0, -1);
            if (key_pressed(KEY_DOWN)  || key_pressed(KEY_S)) set_dir(g, 0,  0,  1);
            if (key_pressed(KEY_LEFT)  || key_pressed(KEY_A)) set_dir(g, 0, -1,  0);
            if (key_pressed(KEY_RIGHT) || key_pressed(KEY_D)) set_dir(g, 0,  1,  0);
        } else {                            /* 2P: P1 = WASD, P2 = panah    */
            if (key_pressed(KEY_W)) set_dir(g, 0,  0, -1);
            if (key_pressed(KEY_S)) set_dir(g, 0,  0,  1);
            if (key_pressed(KEY_A)) set_dir(g, 0, -1,  0);
            if (key_pressed(KEY_D)) set_dir(g, 0,  1,  0);
            if (key_pressed(KEY_UP))    set_dir(g, 1,  0, -1);
            if (key_pressed(KEY_DOWN))  set_dir(g, 1,  0,  1);
            if (key_pressed(KEY_LEFT))  set_dir(g, 1, -1,  0);
            if (key_pressed(KEY_RIGHT)) set_dir(g, 1,  1,  0);
        }
        return;
    }
    if (g->state == ST_PAUSE) {
        if (key_pressed(KEY_ESC)) {          /* dari jeda langsung ke menu  */
            to_menu(g);
            return;
        }
        if (key_pressed(KEY_P) || key_pressed(KEY_ENTER) || key_pressed(KEY_SPACE)) {
            g->state = ST_PLAY;
            g->sceneDirty = 1;           /* gambar ulang arena penuh    */
        }
        return;
    }
    if (g->state == ST_GAMEOVER || g->state == ST_WIN) {
        int up   = key_pressed(KEY_UP)   || key_pressed(KEY_W);
        int down = key_pressed(KEY_DOWN) || key_pressed(KEY_S);
        int go   = key_pressed(KEY_ENTER)|| key_pressed(KEY_SPACE);
        if (up || down) { g->endRow = (g->endRow + 1) % 2; g->endDirty = 1; }
        if (go) {
            sfx(SFX_SELECT);
            if (g->endRow == 0) { play_start(g); return; }            /* PLAY AGAIN */
            to_menu(g);                                               /* MAIN MENU  */
            return;
        }
        if (key_pressed(KEY_ESC)) to_menu(g);                         /* pintasan   */
    }
}

/* --------------------------- update game -------------------------- */
static void game_update(game_t *g) {
    if (g->state != ST_PLAY) return;
    /* timer efek dan power-up hanya berjalan saat bermain. Saat efek
       habis HUD digambar ulang agar indikatornya ikut hilang; hantu
       juga memicu gambar ulang arena karena rintangan yang ditembus
       warnanya tertimpa badan ular. */
    if (g->gandaT > 0) {
        g->gandaT--;
        if (g->gandaT == 0) g->hudDirty = 1;
    }
    if (g->hantuT > 0) {
        g->hantuT--;
        if (g->hantuT == 0) { g->hudDirty = 1; g->sceneDirty = 1; }
    }
    if (g->lambatT > 0) {
        g->lambatT--;
        if (g->lambatT == 0) g->hudDirty = 1;
    }
    if (g->puTimer > 0) {
        g->puTimer--;
        if (g->puTimer == 0 && g->puKind != PU_NONE) {
            draw_cell(g->puCell.x, g->puCell.y, TH()->bg);   /* kedaluwarsa */
            g->puKind = PU_NONE;
        }
    }
    if (g->bannerT > 0) {
        g->bannerT--;
        if (g->bannerT == 0) g->sceneDirty = 1;  /* bersihkan area banner  */
    }
    g->moveTick++;
    if (g->moveTick >= g->moveEvery + (g->lambatT > 0 ? 3 : 0)) {
        g->moveTick = 0;
        if (g->sn[0].alive) snake_step(g, 0);
        if (g->numPlayers == 2 && g->sn[1].alive) snake_step(g, 1);
    }
}

/* ---------------------------- draw game --------------------------- */
/* Perpindahan objek digambar langsung di snake_step (hapus lama, gambar
   baru). game_draw menangani layar penuh saat pindah state, HUD saat
   skor berubah, dan animasi kecil (kedip) setiap frame. */
static void game_draw(game_t *g) {
    unsigned int fc = frame_count();

    if (g->state == ST_MENU) {
        if (g->menuDirty) { menu_screen_draw(g); g->menuDirty = 0; }
        if ((fc & 32))                                    /* teks kedip  */
            text_center(96, "ENTER:SELECT P:PAUSE", TH()->gray, 1);
        else
            fb_rect(0, 96, 160, 6, TH()->bg);
        return;
    }
    if (g->state == ST_SETUP) {
        if (g->setupDirty) { setup_screen_draw(g); g->setupDirty = 0; }
        if ((fc & 32))
            text_center(96, "ENTER:START  ESC:BACK", TH()->gray, 1);
        else
            fb_rect(0, 96, 160, 6, TH()->bg);
        return;
    }
    if (g->state == ST_EXIT) {
        if (g->exitDirty) { exit_screen_draw(); g->exitDirty = 0; }
        if ((fc & 32)) text_center(88, "PRESS ANY KEY", TH()->gray, 1);
        else           fb_rect(0, 88, 160, 6, TH()->bg);
        return;
    }
    if (g->state == ST_PLAY) {
        if (g->sceneDirty) { scene_screen_draw(g); g->sceneDirty = 0; g->hudDirty = 0; }
        if (g->hudDirty)   { hud_draw(g); g->hudDirty = 0; }
        draw_cell(g->food.x, g->food.y,    /* makanan berkedip            */
                  (fc & 16) ? BUAH_WARNA[g->theme][g->fruit] : TH()->food2);
        if (g->puKind != PU_NONE && g->puTimer > 0) {
            draw_cell(g->puCell.x, g->puCell.y, (fc & 8) ? TH()->accent : TH()->food2);
            pu_letter(g->puCell.x << 2, AY0 + (g->puCell.y << 2), g->puKind);
        }
        if (g->bannerT > 0) {                /* umpan balik pindah tahap    */
            fb_rect(36, 44, 88, 24, TH()->bg);
            fb_frame(36, 44, 88, 24, SKIN[g->speedLvl].head);
            text_center(50, TAHAP_TEKS[g->stage - 1], SKIN[g->speedLvl].head, 2);
        }
        return;
    }
    if (g->state == ST_PAUSE) {
        if (g->pauseDirty) { pause_screen_draw(); g->pauseDirty = 0; }
        if ((fc & 32)) text_center(40, "PAUSED", TH()->text, 3);
        else           fb_rect(40, 40, 80, 15, TH()->bg);
        return;
    }
    /* GAME OVER / WIN: pilihan PLAY AGAIN / MAIN MENU digambar end_screen_draw */
    if (g->endDirty) { end_screen_draw(g); g->endDirty = 0; }
}

/* ------------------------------- main ----------------------------- */
static void game_init(game_t *g) {          /* nilai awal (kerangka L.6)   */
    g->state = ST_MENU;  g->best = 0;
    g->menuRow = 0; g->setupRow = 0; g->endRow = 0;   /* kursor di PLAY    */
    g->opt2P = 0; g->optEndless = 0; g->optMap = 2; g->optTheme = 0; g->optWrap = 0;
    g->optSkin1 = 0; g->optSkin2 = 1;   /* P1 hijau, P2 biru; pilih lain di menu */
    g->theme = 0; g->map = 2; g->numPlayers = 1; g->winner = -1;
    g->puKind = PU_NONE; g->puTimer = 0;
    g->gandaT = g->hantuT = g->lambatT = 0;
    g->menuDirty = 1; g->setupDirty = 0; g->exitDirty = 0; g->hudDirty = 0; g->pauseDirty = 0; g->endDirty = 0;
    g->sceneDirty = 0;
    led_set(0);
    score_show(0, 0);
}

int main(void) {
    hal_init();
    game_init(&G);

    for (;;) {                            /* loop utama 60 FPS */
        wait_vsync();
        game_input(&G);
        game_update(&G);
        game_draw(&G);
    }
}

