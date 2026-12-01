/* =====================================================================
   SNAKE DELUXE: OVERDRIVE EDITION — Proyek Akhir Sistem Tertanam
   Game 2D pada prosesor RISC-V RV32I di FPGA Basys 3
   Framebuffer 160x120 piksel (RGB332), monitor VGA 640x480 @ 60 FPS.

   Fitur Utama:
     - 2 Mode Permainan : 1P (5 STAGE dengan FINAL BOSS di stage 5, atau
                          ENDLESS) dan 2P VERSUS di satu keyboard
                          (P1 = WASD, P2 = panah / tombol board)
     - Boss Survival    : 3 Nyawa (ikon hati + LED 13-15), kena BADAN/EKOR
                          = ekor copot (tidak mati), kena KEPALA = -1 nyawa
                          + kebal berkedip 2 detik
     - Overdrive Booster: Kapsul energi + ikon petir di HUD, glow saat
                          READY, bar berkurang halus saat aktif, plus
                          aura neon & jejak partikel pada ular
     - 3 Ikon Power-Up  : Permata 2X, Hantu Mini (Ghost), Jam Pasir (Slow)
     - Transisi Stage   : Ular diam (freeze) selama countdown 3-2-1 dan
                          tampil jelas di bawah banner agar siap lanjut
     - Kontrol Kecepatan: AUTO (akselerasi bertahap) atau Manual
                          (SLOW / NORMAL / FAST / TURBO)
     - 4 Bentuk Buah Pixel-Art Unik: APEL (10), CERI (15),
                          ANGGUR (20), BELIMBING/STAR (25)
     - Optimasi RV32I   : Bebas operasi pembagian (/) & modulo (%),
                          partikel & redraw hemat CPU tanpa flicker
   ===================================================================== */

#include "hal.h"

#ifndef RGB
#define RGB(r, g, b) ((unsigned char)(((r) & 0xE0) | (((g) >> 3) & 0x1C) | ((b) >> 6)))
#endif

#ifdef GAME_SFX
void hal_sfx(int id);
static void sfx(int id) { hal_sfx(id); }
#else
static void sfx(int id) { (void)id; }
#endif
enum { SFX_EAT = 0, SFX_POWER, SFX_DIE, SFX_SELECT, SFX_WIN };

/* ------------------------- konstanta game ------------------------- */
#define GW           40              /* lebar arena dalam sel (40x4 = 160) */
#define GH           28              /* tinggi arena dalam sel (28x4 = 112)*/
#define CELL         4               /* ukuran sel dalam piksel            */
#define HUD_H        8               /* tinggi HUD atas                    */
#define AY0          HUD_H           /* piksel-Y awal arena                */
#define SNAKE_MAX    64              /* panjang maksimum ular (pangkat 2)  */
#define SNAKE_MASK   (SNAKE_MAX - 1) /* bitmask pengganti modulo % 64      */
#define FOOD_PTS     1               /* poin buah: 1/2/3/4 (x2 saat GANDA)  */
#define STAGE_MAX    5
#define STAGE_PTS    20              /* ~8 buah per stage                  */
#define T_BANNER     96              /* 96 frame = 3x32 frame (3..2..1)    */
#define T_BOOST      192             /* 192 >> 4 = 12px draining bar halus */
#define SPEED_START  7               /* ritme AUTO lebih nyaman (7 -> 3)   */
#define SPEED_MIN    3
#define PU_LIFETIME  480
#define T_GANDA      600
#define T_HANTU      360
#define T_LAMBAT     480

#define BOSS_MAX_HP  96              /* 96 >> 1 = 48px bar, pas 2 digit 7-seg */
#define BOSS_DMG     8               /* 12 hit normal, 6 hit saat 2x DMG   */
#define BOSS_LIVES   3               /* 3 nyawa khusus Boss Mode           */
#define T_INVULN     120             /* 2 detik kebal + kedip pas kena hit */
#define MAX_PROJ     8

#define NAMA_KELOMPOK "GROUP 3 - RV32I"

/* --------------------------- tipe data ---------------------------- */
typedef struct { unsigned char x, y; } cell_t;
typedef struct {
    unsigned char bg, bg2, wall, obst, food, food2, text, gray, accent, deco;
} theme_t;
typedef struct {
    unsigned char head, body, stripe, dark;
} skin_t;

typedef enum {
    ST_MENU = 0, ST_SETUP, ST_PLAY, ST_PAUSE, ST_GAMEOVER, ST_WIN, ST_GUIDE
} state_t;

typedef enum { PU_NONE = 0, PU_GANDA, PU_HANTU, PU_LAMBAT } pu_t;
typedef enum { GM_ARCADE = 0, GM_2P } gmode_t;
typedef enum { SPD_AUTO = 0, SPD_SLOW, SPD_NORMAL, SPD_FAST, SPD_TURBO } speedopt_t;

typedef struct {
    cell_t  body[SNAKE_MAX];
    int     head;
    int     len;
    int     dirX, dirY;
    int     pdx, pdy, pend;
    int     grow;
    int     alive;
    int     score;
} snake_t;

typedef struct {
    int active;
    int gx, gy;          /* posisi kiri-atas bos dalam sel (ukuran 3x3 sel) */
    int dirX;
    int hp, maxHp;
    int phase;
    int moveTick;
    int atkTick;
    int dashState;       /* 0=patroli, 1=telegraph warning, 2=dash, 3=balik */
    int dashTimer;
    int dashCol;
    int flashT;
    int frightT;         /* timer mode FRIGHTENED (biru ala Pac-Man, 2x DMG)*/
    int lastWarnOn;      /* cache state warning agar tidak redraw tiap frame*/
} boss_t;

typedef struct {
    int active;
    int gx, gy;
    int dx, dy;
    int fromPlayer;
    int tick;
} proj_t;

typedef struct {
    state_t state;
    snake_t sn[2];
    int     numPlayers;
    int     winner;
    cell_t  food;
    int     fruit;            /* 0=APEL, 1=CERI, 2=ANGGUR, 3=BELIMBING       */
    pu_t    puKind;
    cell_t  puCell;
    int     puTimer;
    int     gandaT, hantuT, lambatT;
    int     boostCharge;      /* 0..3 (penuh tiap 3 buah, SPACE = Overdrive) */
    int     boostT;           /* durasi Overdrive aktif (192..0)             */
    int     bossLives;        /* 3 nyawa khusus saat FINAL BOSS (stage 5)    */
    int     bossFight;        /* 1 = sedang di arena FINAL BOSS              */
    int     invulnT;          /* timer kebal sementara + kedip (2 detik)     */
    int     best;
    int     foods;
    int     stage, stageBase;
    int     bannerT;
    int     moveEvery, moveTick, speedLvl;
    int     wrap;
    int     theme, map;
    int     menuRow, setupRow, endRow;

    /* Opsi di SETTINGS */
    int     optMode;          /* 0=1 PLAYER, 1=2 PLAYERS                     */
    int     optSpeed;         /* 0=AUTO, 1=SLOW, 2=NORMAL, 3=FAST, 4=TURBO   */
    int     opt2P;
    int     optMap, optTheme, optWrap;
    int     optEndless, endless;
    int     optSkin1, optSkin2;

    /* Entitas Bos, Peluru, Partikel, & Demo Menu */
    boss_t  boss;
    proj_t  proj[MAX_PROJ];
    int     demoIdx;

    /* Dirty flags & cache rendering bebas-flicker */
    int     menuDirty, setupDirty, guideDirty, hudDirty, pauseDirty, endDirty, sceneDirty;
    int     lastFruitPulse;   /* cache animasi buah agar redraw tiap 8 frame */
    int     lastPuPulse;      /* cache animasi power-up                      */
    int     lastBoostAnim;    /* cache animasi kapsul booster di HUD         */
    int     bannerDrawn;      /* frame banner stage cukup digambar 1x        */
    int     lastBannerSec;    /* cache angka countdown 3..2..1               */
    int     lastBannerBarW;   /* cache lebar bar transisi agar hemat CPU     */
} game_t;

/* --------------------------- tema warna ---------------------------- */
static const theme_t THEMES[4] = {
    /* CYBER NEON */
    { RGB(0,16,32),     RGB(0,24,48),     0x1F, RGB(184,32,144), 0xE3, 0xFF, 0x92, 0x1F, 0xFC, RGB(32,96,144) },
    /* CLASSIC ARCADE */
    { 0x00,             RGB(0,24,0),      0x1C, RGB(192,48,48),  0xE0, 0xFF, 0x92, 0x1C, 0xFC, 0x08 },
    /* SAKURA JAPAN */
    { RGB(248,216,232), RGB(236,196,216), RGB(96,48,72), RGB(184,64,96), RGB(200,32,64), 0x24, RGB(136,88,108), RGB(200,32,64), RGB(160,32,96), RGB(216,136,168) },
    /* SOLAR SUNSET */
    { RGB(32,12,20),    RGB(48,20,28),    0xFC, RGB(160,64,32),  0xF0, 0xFF, 0xB6, 0xFC, 0x1F, RGB(128,64,48) },
};
static const char *TEMA_NAMA[4] = { "CYBER", "CLASSIC", "SAKURA", "SOLAR" };

static const unsigned char BUAH_PTS[4] = { FOOD_PTS, 2, 3, 4 };
static const unsigned char BUAH_WARNA[4][4] = {
    /* apel  ceri  anggur belimbing */
    { 0xE0,  0xE3,  0x57,  0xFC },   /* CYBER   */
    { 0xE0,  0xE3,  0x93,  0xFC },   /* CLASSIC */
    { 0xC4,  0xE0,  0x6D,  0xF0 },   /* SAKURA  */
    { 0xE0,  0xE3,  0x1F,  0xFC },   /* SOLAR   */
};

/* ------------------------- peta / rintangan ------------------------ */
static const unsigned char MAP_RECTS[4][9][4] = {
    { {0,0,0,0} },                                                    /* EMPTY  */
    { {8,6,4,1}, {28,6,4,1}, {8,20,4,1}, {28,20,4,1} },               /* LIGHT  */
    { {8,6,4,1}, {28,6,4,1}, {8,20,4,1}, {28,20,4,1}, {17,12,6,2} },  /* NORMAL */
    { {5,6,4,1}, {31,6,4,1}, {5,20,4,1}, {31,20,4,1}, {17,12,6,2},    /* HARD   */
      {9,3,1,4}, {30,3,1,4}, {15,22,2,3}, {23,22,2,3} },
};
static const int MAP_N[4] = { 0, 4, 5, 9 };
static const char *PETA_NAMA[4]  = { "EMPTY", "LIGHT", "NORMAL", "HARD" };
static const char *MODE_NAMA[2]  = { "1 PLAYER", "2 PLAYERS" };
static const char *SPEED_NAMA[5] = { "AUTO", "SLOW", "NORMAL", "FAST", "TURBO" };
static const unsigned char SPEED_FRAMES[5] = { SPEED_START, 8, 5, 3, 2 };

static const char *TAHAP_TEKS[STAGE_MAX] = {
    "STAGE 1", "STAGE 2", "STAGE 3", "STAGE 4", "BOSS FIGHT"
};

/* --------------------- skin ular 4-shade -------------------------- */
static const skin_t SKIN[5] = {
    /* head              body              stripe            dark */
    { RGB(64,255,96),    0x1C,             RGB(160,255,160), 0x08 },           /* EMERALD GREEN */
    { RGB(64,240,255),   0x1B,             0xFF,             RGB(0,64,128) },  /* NEON CYAN     */
    { RGB(255,160,32),   0xF0,             0xFC,             RGB(112,32,0) },  /* BLAZE ORANGE  */
    { RGB(255,96,224),   0xE3,             0xFF,             RGB(96,0,64) },   /* HYPER MAGENTA */
    { 0xFF,              0xFC,             RGB(255,224,96),  RGB(128,80,0) },  /* ROYAL GOLD    */
};
static const char *SKIN_NAMA[6] = { "GREEN", "CYAN", "ORANGE", "MAGENTA", "GOLD", "AUTO" };

static const unsigned char SPR_SNAKE_LOGO[8] = {
    0x3C, 0x7E, 0xDB, 0xFF, 0xFF, 0x7E, 0x3C, 0x18
};
static const unsigned char SPR_CROWN[8] = {
    0x00, 0x81, 0xBD, 0xFF, 0xFF, 0x7E, 0x00, 0x00
};

static const cell_t DECO_PTS[8] = {
    {3,3}, {36,3}, {3,25}, {36,25}, {19,10}, {19,17}, {13,2}, {26,25}
};

/* ------------------------- deklarasi forward ----------------------- */
static game_t G;
static void spawn_food_and_power(game_t *g);
static void stage_advance(game_t *g);
static void draw_powerup_sprite(int px, int py, pu_t k, int pulse);
static void draw_powerup_cell(const game_t *g, int gx, int gy, int pulse);
static void boss_draw(const game_t *g);
static void boss_update_leds(const game_t *g);
static void boss_lose_life(game_t *g, int respawn);
static void snake_cut_body(game_t *g, int si, int hitK);
static void spawn_projectile(game_t *g, int gx, int gy, int dx, int dy, int fromPlayer);

static const theme_t *TH(void) { return &THEMES[G.theme]; }

/* Random dalam rentang [lo..hi] tanpa operasi modulo (%) untuk RV32I */
static int rand_range(int lo, int hi) {
    int span = hi - lo + 1;
    int mask = (span <= 32) ? 31 : 63;
    int v;
    do {
        v = (int)(rand16() & mask);
    } while (v >= span);
    return lo + v;
}

/* ------------------------- helper arena & gambar ------------------- */
static unsigned char arena_bg_color(int gx, int gy) {
    const theme_t *t = TH();
    return ((gx + gy) & 1) ? t->bg2 : t->bg;
}

static void draw_cell(int gx, int gy, unsigned char c) {
    if ((unsigned)gx >= GW || (unsigned)gy >= GH) return;
    fb_rect(gx << 2, AY0 + (gy << 2), CELL, CELL, c);
}

/* Sprite 4x4: tiap baris = 4 nibble (0 kosong, 1 warna buah, 2 kilau, 3 daun, 4 tangkai) */
static void draw_pat(int px, int py, const unsigned short *rows, const unsigned char *pal) {
    int r, c;
    for (r = 0; r < 4; r++)
        for (c = 0; c < 4; c++) {
            int n = (rows[r] >> ((3 - c) << 2)) & 15;
            if (n) fb_pixel(px + c, py + r, pal[n]);
        }
}

/* Gambar 4 bentuk buah pixel-art yang unik di dalam sel 4x4:
   0 APEL, 1 CERI KEMBAR, 2 ANGGUR, 3 BELIMBING (starfruit) */
static void draw_fruit_sprite(int px, int py, int fruit, int themeIdx, int pulse) {
    static const unsigned short FRUIT[4][4] = {
        { 0x0430, 0x1211, 0x1111, 0x0110 },
        { 0x0330, 0x0330, 0x2121, 0x1111 },
        { 0x0330, 0x1210, 0x0121, 0x0110 },
        { 0x0110, 0x1211, 0x1121, 0x0110 },
    };
    unsigned char pal[5];
    pal[1] = BUAH_WARNA[themeIdx][fruit & 3];
    pal[2] = pulse ? 0xFF : 0xFC;
    pal[3] = (themeIdx == 2) ? RGB(32,144,64) : 0x1C;
    pal[4] = RGB(96,64,16);
    draw_pat(px, py, FRUIT[fruit & 3], pal);
}

static void draw_fruit_cell(const game_t *g, int gx, int gy, int pulse) {
    if ((unsigned)gx >= GW || (unsigned)gy >= GH) return;
    draw_cell(gx, gy, arena_bg_color(gx, gy));
    draw_fruit_sprite(gx << 2, AY0 + (gy << 2), g->fruit, g->theme, pulse);
}

/* Redesain 3 ikon Booster / Power-Up pixel-art 4x4 (Permata 2X, Hantu Mini, Jam Pasir) */
static void draw_powerup_sprite(int px, int py, pu_t k, int pulse) {
    static const unsigned short PU[4][4] = {
        { 0x0110, 0x1311, 0x2132, 0x0220 },   /* GANDA : permata emas      */
        { 0x0110, 0x1212, 0x1111, 0x0101 },   /* HANTU : siluet (pulse 0)  */
        { 0x0110, 0x1212, 0x1111, 0x1010 },   /* HANTU : siluet (pulse 1)  */
        { 0x1111, 0x0230, 0x0320, 0x1111 },   /* LAMBAT: jam pasir         */
    };
    unsigned char pal[4];
    int idx;
    if (k == PU_GANDA) {
        pal[1] = pulse ? 0xFC : 0xF0;  pal[2] = 0xF0;  pal[3] = pulse ? 0xFF : 0xFC;
        idx = 0;
    } else if (k == PU_HANTU) {
        pal[1] = pulse ? 0xFF : 0x1F;  pal[2] = pulse ? 0x1B : 0x00;  pal[3] = 0;
        idx = pulse ? 2 : 1;
    } else {
        pal[1] = 0x1F;
        pal[2] = pulse ? 0xFF : 0x1B;  pal[3] = pulse ? 0x1B : 0xFC;
        idx = 3;
    }
    draw_pat(px, py, PU[idx], pal);
}

static void draw_powerup_cell(const game_t *g, int gx, int gy, int pulse) {
    if ((unsigned)gx >= GW || (unsigned)gy >= GH) return;
    draw_cell(gx, gy, arena_bg_color(gx, gy));
    draw_powerup_sprite(gx << 2, AY0 + (gy << 2), g->puKind, pulse);
}

static int obst_hit(int gx, int gy) {
    int i;
    const unsigned char (*R)[4];
    if (G.bossFight) return 0;
    R = MAP_RECTS[G.map];
    for (i = 0; i < MAP_N[G.map]; i++) {
        int ox = R[i][0], oy = R[i][1];
        if (gx >= ox && gx < ox + R[i][2] && gy >= oy && gy < oy + R[i][3]) return 1;
    }
    return 0;
}

static void restore_cell(const game_t *g, int gx, int gy) {
    const theme_t *t = TH();
    if ((unsigned)gx >= GW || (unsigned)gy >= GH) return;
    if (!g->wrap && (gx == 0 || gx == GW - 1 || gy == 0 || gy == GH - 1)) {
        draw_cell(gx, gy, t->wall);
        return;
    }
    if (obst_hit(gx, gy)) {
        draw_cell(gx, gy, t->obst);
        return;
    }
    draw_cell(gx, gy, arena_bg_color(gx, gy));
    if (g->state == ST_PLAY && g->food.x == gx && g->food.y == gy) {
        draw_fruit_sprite(gx << 2, AY0 + (gy << 2), g->fruit, g->theme, 1);
    }
    if (g->puKind != PU_NONE && g->puTimer > 0 &&
        g->puCell.x == gx && g->puCell.y == gy) {
        draw_powerup_sprite(gx << 2, AY0 + (gy << 2), g->puKind, 1);
    }
}

static int boss_hit_cell(const game_t *g, int gx, int gy) {
    if (!g->boss.active) return 0;
    return (gx >= g->boss.gx && gx < g->boss.gx + 3 &&
            gy >= g->boss.gy && gy < g->boss.gy + 3);
}

/* Cek indeks segmen ular di sel (gx, gy): 0=kepala, >=1=badan/ekor, -1=tidak kena */
static int snake_hit_segment(const game_t *g, int si, int gx, int gy) {
    const snake_t *sn = &g->sn[si];
    int k;
    if (!sn->alive) return -1;
    for (k = 0; k < sn->len; k++) {
        int idx = (sn->head - 1 - k) & SNAKE_MASK;
        if (sn->body[idx].x == gx && sn->body[idx].y == gy) return k;
    }
    return -1;
}

static int on_snake(const game_t *g, int gx, int gy) {
    int s;
    for (s = 0; s < g->numPlayers; s++) {
        if (snake_hit_segment(g, s, gx, gy) >= 0) return 1;
    }
    return 0;
}

static int cell_free(const game_t *g, int gx, int gy) {
    if (g->puKind != PU_NONE && g->puTimer > 0 &&
        g->puCell.x == gx && g->puCell.y == gy) return 0;
    if (g->food.x == gx && g->food.y == gy && g->state == ST_PLAY) return 0;
    if (obst_hit(gx, gy)) return 0;
    if (boss_hit_cell(g, gx, gy)) return 0;
    return !on_snake(g, gx, gy);
}

static int xmin_of(const game_t *g) { return g->wrap ? 0 : 1; }
static int xmax_of(const game_t *g) { return g->wrap ? GW - 1 : GW - 2; }
static int ymin_of(const game_t *g) {
    if (g->bossFight) return 6;
    return g->wrap ? 0 : 1;
}
static int ymax_of(const game_t *g) { return g->wrap ? GH - 1 : GH - 2; }

static void text_center(int y, const char *s, unsigned char c, int skala) {
    fb_text_big((160 - fb_text_width(s, skala)) >> 1, y, s, c, skala);
}

static void draw_marker(int x, int y, unsigned char c) {
    fb_pixel(x, y, c);
    fb_pixel(x + 1, y + 1, c);
    fb_pixel(x + 2, y + 2, c);
    fb_pixel(x + 1, y + 3, c);
    fb_pixel(x, y + 4, c);
}

/* --------------------- tekstur ular berdimensi --------------------- */
static void snake_color(int si, unsigned char *head, unsigned char *body,
                        unsigned char *stripe, unsigned char *dark) {
    int idx;
    if (G.numPlayers == 2) idx = (si == 0) ? G.optSkin1 : G.optSkin2;
    else                   idx = G.optSkin1;
    if (idx == 5) idx = G.speedLvl;
    *head   = SKIN[idx].head;
    *body   = SKIN[idx].body;
    *stripe = SKIN[idx].stripe;
    *dark   = SKIN[idx].dark;

    if (si == 0 && G.invulnT > 0 && ((G.invulnT >> 2) & 1)) {
        *head = 0xFF; *body = 0xE0; *stripe = 0xFF; *dark = 0x80;
    } else if (si == 0 && G.boostT > 0) {
        /* Aura Overdrive Neon: kilau cyan-emas bergantian saat boost aktif */
        if ((G.boostT >> 2) & 1) {
            *head = 0xFF; *body = 0x1F; *stripe = 0xFC; *dark = RGB(0,64,160);
        } else {
            *head = 0xFC; *body = 0x1B; *stripe = 0xFF; *dark = RGB(0,96,192);
        }
    } else if (G.hantuT > 0) {
        *head = 0xFF; *body = TH()->gray; *stripe = 0xFF; *dark = 0x49;
    }
}

/* Kepala ular sculpted: moncong membulat, kerah leher gelap, & mata tajam.
   Pola 4x4 (baris = dari belakang ke depan, kolom = lebar) diputar sesuai arah. */
static void draw_snake_head(int gx, int gy, int dirX, int dirY,
                            unsigned char headC, unsigned char stripeC, unsigned char darkC) {
    static const unsigned char PAT[16] = { 2,1,1,2,  1,3,3,1,  4,5,5,4,  0,1,1,0 };
    int px = gx << 2, py = AY0 + (gy << 2);
    unsigned char pal[6];
    int u, v;
    pal[1] = headC; pal[2] = darkC; pal[3] = stripeC; pal[4] = 0xFF;
    pal[5] = (G.boostT > 0) ? 0xE0 : ((G.hantuT > 0) ? 0x1F : 0x00);

    draw_cell(gx, gy, arena_bg_color(gx, gy));
    for (u = 0; u < 4; u++) {
        for (v = 0; v < 4; v++) {
            int c = PAT[(u << 2) + v], x, y;
            if (!c) continue;
            if (dirX > 0)      { x = u;     y = v; }
            else if (dirX < 0) { x = 3 - u; y = v; }
            else if (dirY < 0) { x = v;     y = 3 - u; }
            else               { x = v;     y = u; }
            fb_pixel(px + x, py + y, pal[c]);
        }
    }
}

/* Segmen badan bertekstur sisik 3D + outline gelap agar lilitan terbaca jelas */
static void draw_snake_seg(int gx, int gy, int k,
                           unsigned char bodyC, unsigned char stripeC, unsigned char darkC) {
    int px = gx << 2, py = AY0 + (gy << 2);
    fb_rect(px, py, 4, 4, darkC);
    fb_rect(px, py, 3, 3, bodyC);
    if (k & 1) {
        fb_pixel(px + 1, py + 1, stripeC);
        fb_pixel(px + 2, py + 2, stripeC);
    } else {
        fb_pixel(px + 2, py + 1, stripeC);
        fb_pixel(px + 1, py + 2, bodyC);
    }
}

/* Ujung ekor meruncing ke arah segmen sebelumnya */
static void draw_snake_tail(int gx, int gy, int nextX, int nextY,
                            unsigned char bodyC, unsigned char darkC) {
    int px = gx << 2, py = AY0 + (gy << 2);
    int dx = nextX - gx, dy = nextY - gy;
    if (dx > 1) dx = -1; else if (dx < -1) dx = 1;
    if (dy > 1) dy = -1; else if (dy < -1) dy = 1;

    draw_cell(gx, gy, arena_bg_color(gx, gy));
    if (dx) {                                   /* ekor meruncing horizontal */
        int ax = (dx > 0) ? 2 : 0;
        fb_rect(px + ax, py, 2, 4, darkC);
        fb_rect(px + ax, py + 1, 2, 2, bodyC);
        fb_rect(px + 2 - ax, py + 1, 2, 2, bodyC);
    } else {                                    /* vertikal */
        int ay = (dy > 0) ? 2 : 0;
        fb_rect(px, py + ay, 4, 2, darkC);
        fb_rect(px + 1, py + ay, 2, 2, bodyC);
        fb_rect(px + 1, py + 2 - ay, 2, 2, bodyC);
    }
}

/* Redraw tubuh ular saja tanpa me-render ulang seluruh 1.120 sel arena */
static void redraw_snakes_only(const game_t *g) {
    int s, k;
    for (s = 0; s < g->numPlayers; s++) {
        const snake_t *sn = &g->sn[s];
        unsigned char hc, bc, sc, dc;
        if (!sn->alive) continue;
        snake_color(s, &hc, &bc, &sc, &dc);
        for (k = 0; k < sn->len; k++) {
            int idx = (sn->head - 1 - k) & SNAKE_MASK;
            if (k == 0) {
                draw_snake_head(sn->body[idx].x, sn->body[idx].y,
                                sn->dirX, sn->dirY, hc, sc, dc);
            } else if (k == sn->len - 1 && sn->len >= 2) {
                int prevIdx = (sn->head - k) & SNAKE_MASK;
                draw_snake_tail(sn->body[idx].x, sn->body[idx].y,
                                sn->body[prevIdx].x, sn->body[prevIdx].y, bc, dc);
            } else {
                draw_snake_seg(sn->body[idx].x, sn->body[idx].y, k, bc, sc, dc);
            }
        }
    }
}

/* ----------------------------- HUD -------------------------------- */
static void draw_heart(int px, int py, unsigned char col, unsigned char hi) {
    fb_pixel(px + 1, py,     col); fb_pixel(px + 3, py,     col);
    fb_rect(px,      py + 1, 5, 1, col);
    fb_rect(px + 1,  py + 2, 3, 1, col);
    fb_pixel(px + 2, py + 3, col);
    if (hi) fb_pixel(px + 1, py + 1, hi);
}

/* Redesain Booster Gauge: Ikon Petir 4x5 + Kapsul Energi Bersudut 15x5 (total 20x5) */
static void hud_draw_boost(const game_t *g, int x, int anim) {
    const theme_t *t = TH();
    int cx = x + 5; /* posisi kapsul energi (x+5 .. x+19) */
    int active = (g->boostT > 0);
    int ready  = (!active && g->boostCharge >= 3);
    int pulse  = anim & 1;
    unsigned char boltC, borderC;

    /* Bersihkan area gauge saja (20x5) agar redraw animasi bebas flicker */
    fb_rect(x, 1, 20, 5, t->bg);

    if (active) {
        boltC   = pulse ? 0xFF : 0xFC;
        borderC = pulse ? 0xFC : 0x1F;
    } else if (ready) {
        boltC   = pulse ? 0xFC : 0xFF;
        borderC = pulse ? 0xFC : 0x1F;
    } else if (g->boostCharge > 0) {
        boltC   = 0x1F;
        borderC = t->wall;
    } else {
        boltC   = t->gray;
        borderC = t->gray;
    }

    /* 1. Ikon Petir (4x5 px) di sebelah kiri kapsul */
    fb_pixel(x + 2, 1, boltC); fb_pixel(x + 3, 1, boltC);
    fb_pixel(x + 1, 2, boltC); fb_pixel(x + 2, 2, boltC);
    fb_rect(x,      3, 4, 1, boltC);
    fb_pixel(x + 2, 4, boltC);
    fb_pixel(x + 1, 5, boltC);

    /* 2. Bingkai kapsul bersudut miring (15x5 px) */
    fb_rect(cx + 1,  1, 13, 1, borderC);
    fb_rect(cx + 1,  5, 13, 1, borderC);
    fb_rect(cx,      2,  1, 3, borderC);
    fb_rect(cx + 14, 2,  1, 3, borderC);

    if (active) {
        /* Mode Overdrive Aktif: bar energi berkurang halus 12..1 px (tanpa div!) */
        int w = (g->boostT + 15) >> 4;
        if (w > 12) w = 12;
        if (w > 0) {
            fb_rect(cx + 2, 2, w, 1, 0xFC); /* kilau emas atas     */
            fb_rect(cx + 2, 3, w, 1, 0x1F); /* inti neon cyan      */
            fb_rect(cx + 2, 4, w, 1, 0xE3); /* glow magenta bawah  */
            /* Ujung bar berkilau putih */
            fb_rect(cx + 1 + w, 2, 1, 3, 0xFF);
        }
    } else {
        /* 3 Sel Energi 3x3 px di dalam kapsul */
        int i;
        int wave = anim & 3;
        for (i = 0; i < 3; i++) {
            int bx = cx + 2 + (i << 2); /* cx+2, cx+6, cx+10 */
            if (i < g->boostCharge) {
                unsigned char mainC = ready ? (pulse ? 0xFC : 0x1F) : 0x1F;
                unsigned char lowC  = ready ? 0xF0 : 0x1B;
                fb_rect(bx, 2, 3, 2, mainC);
                fb_rect(bx, 4, 3, 1, lowC);
                /* Kilau highlight bergerak saat READY, statis saat charging */
                if (ready && wave == i) {
                    fb_rect(bx, 2, 3, 3, 0xFF);
                } else {
                    fb_pixel(bx, 2, 0xFF);
                }
            } else {
                /* Slot kosong dengan titik tengah redup */
                fb_pixel(bx + 1, 3, t->deco);
            }
        }
    }
}

static void hud_draw(const game_t *g) {
    const theme_t *t = TH();
    int anim = (int)((frame_count() >> 3) & 3);
    fb_rect(0, 0, 160, HUD_H, t->bg);
    fb_rect(0, HUD_H - 1, 160, 1, t->wall);

    if (g->bossFight) {
        int barW = g->boss.hp >> 1; /* 0..48 piksel, 1 siklus CPU tanpa div! */
        int i;
        unsigned char hpCol = g->boss.frightT > 0 ? 0x1F :
                              (g->boss.hp > 64 ? 0x1C : (g->boss.hp > 32 ? 0xFC : 0xE0));
        fb_text(2, 1, "BOSS", 0xE0);
        fb_frame(19, 1, 50, 5, t->text);
        if (barW > 0) fb_rect(20, 2, barW, 3, hpCol);
        fb_text(70, 1, g->boss.frightT > 0 ? "FR" :
                       (g->boss.phase == 3 ? "P3" : (g->boss.phase == 2 ? "P2" : "P1")), hpCol);
        /* 3 ikon nyawa (hati) di HUD */
        for (i = 0; i < BOSS_LIVES; i++) {
            int hx = 79 + i * 6;
            if (i < g->bossLives) draw_heart(hx, 2, 0xE0, 0xFF);
            else                  draw_heart(hx, 2, t->gray, 0);
        }
        hud_draw_boost(g, 97, anim);
        fb_number(119, 1, g->sn[0].score, t->food);
    } else if (g->numPlayers == 2) {
        unsigned char c1, b1, s1, d1, c2, b2, s2, d2;
        snake_color(0, &c1, &b1, &s1, &d1); snake_color(1, &c2, &b2, &s2, &d2);
        fb_text(2, 1, "P1", t->text);
        fb_number(11, 1, g->sn[0].score, c1);
        fb_text(26, 1, "P2", t->text);
        fb_number(40, 1, g->sn[1].score, c2);
        fb_text(57, 1, SPEED_NAMA[g->optSpeed], t->accent);
        hud_draw_boost(g, 97, anim);
    } else {
        fb_text(2, 1, "SC", t->text);
        fb_number(11, 1, g->sn[0].score, t->food);
        fb_text(30, 1, "HI", t->accent);
        fb_number(39, 1, g->best, t->accent);
        if (g->optSpeed == SPD_AUTO) {
            fb_text(60, 1, "LV", t->text);
            fb_number(70, 1, g->speedLvl + 1, t->text);
        } else {
            fb_text(60, 1, SPEED_NAMA[g->optSpeed], t->accent);
        }
        hud_draw_boost(g, 97, anim);
    }

    /* Buah aktif & ikon mini power-up aktif di sisi kanan HUD */
    draw_fruit_sprite(153, 1, g->fruit, g->theme, 1);
    {
        int x = 147;
        if (g->gandaT > 0)  { draw_powerup_sprite(x, 1, PU_GANDA, 1);  x -= 6; }
        if (g->hantuT > 0)  { draw_powerup_sprite(x, 1, PU_HANTU, 1);  x -= 6; }
        if (g->lambatT > 0) { draw_powerup_sprite(x, 1, PU_LAMBAT, 1); }
    }
}

/* ------------------------- layar menu ----------------------------- */
#define MENU_ROWS  3     /* PLAY / SETTINGS / GUIDE */
#define SETUP_ROWS 8     /* MODE, SPEED, ARENA, THEME, WALL, LEVEL, SKIN P1, SKIN P2 */

static void menu_row_draw(const game_t *g, int row) {
    int y = 52 + row * 12;
    const theme_t *t = TH();
    const char *lab = row == 0 ? "PLAY" : (row == 1 ? "SETTINGS" : "GUIDE");
    int w = fb_text_width(lab, 1);
    int rx = (160 - w) >> 1;
    fb_rect(36, y - 2, 88, 9, t->bg);
    if (row == g->menuRow) {
        fb_frame(44, y - 2, 72, 9, t->accent);
        draw_marker(rx - 8, y, t->accent);
        draw_marker(rx + w + 5, y, t->accent);
    }
    fb_text(rx, y, lab, row == g->menuRow ? t->accent : t->text);
}

static void setup_row_draw(const game_t *g, int row) {
    int y = 23 + row * 9;
    const theme_t *t = TH();
    const char *kname =
        row == 0 ? "MODE" :
        row == 1 ? "SPEED" :
        row == 2 ? "ARENA" :
        row == 3 ? "THEME" :
        row == 4 ? "WALL" :
        row == 5 ? "LEVEL" :
        row == 6 ? "SKIN P1" : "SKIN P2";

    fb_rect(12, y - 1, 136, 8, t->bg);
    fb_text(22, y, kname, row == g->setupRow ? t->accent : t->text);

    if (row == 0) fb_text(82, y, MODE_NAMA[g->optMode], t->food);
    if (row == 1) fb_text(82, y, SPEED_NAMA[g->optSpeed],
                          g->optSpeed == SPD_AUTO ? t->food : t->accent);
    if (row == 2) fb_text(82, y, PETA_NAMA[g->optMap], t->food);
    if (row == 3) fb_text(82, y, TEMA_NAMA[g->optTheme], t->food);
    if (row == 4) fb_text(82, y, g->optWrap ? "WRAP" : "SOLID", t->food);
    if (row == 5) fb_text(82, y, g->optEndless ? "ENDLESS" : "STAGE+BOSS", t->food);
    if (row == 6) fb_text(82, y, SKIN_NAMA[g->optSkin1], t->food);
    if (row == 7) fb_text(82, y, SKIN_NAMA[g->optSkin2], t->food);

    if (row == g->setupRow) draw_marker(14, y, t->accent);
}

static void menu_attract_step(game_t *g) {
    const theme_t *t = TH();
    int idx = g->demoIdx;
    int tail = idx - 12;
    int gx, gy;
    if (tail < 0) tail += 120;

    if (tail < 36)      { gx = 2 + tail; gy = 1; }
    else if (tail < 60) { gx = 37; gy = 1 + (tail - 36); }
    else if (tail < 96) { gx = 37 - (tail - 60); gy = 25; }
    else                { gx = 1; gy = 25 - (tail - 96); }
    fb_rect(gx << 2, gy << 2, 3, 3, t->bg);

    if (idx < 36)       { gx = 2 + idx; gy = 1; }
    else if (idx < 60)  { gx = 37; gy = 1 + (idx - 36); }
    else if (idx < 96)  { gx = 37 - (idx - 60); gy = 25; }
    else                { gx = 1; gy = 25 - (idx - 96); }
    fb_rect(gx << 2, gy << 2, 3, 3, (idx & 1) ? t->wall : t->accent);

    idx++;
    g->demoIdx = (idx >= 120) ? 0 : idx;
}

static void menu_screen_draw(const game_t *g) {
    const theme_t *t = TH();
    int tw = fb_text_width("SNAKE", 4);
    int tx = (160 - tw) >> 1;
    int r;

    fb_clear(t->bg);
    fb_frame(1, 1, 158, 118, t->wall);
    fb_rect(1, 1, 8, 2, t->accent);   fb_rect(1, 1, 2, 8, t->accent);
    fb_rect(151, 1, 8, 2, t->accent); fb_rect(157, 1, 2, 8, t->accent);
    fb_rect(1, 117, 8, 2, t->accent); fb_rect(1, 111, 2, 8, t->accent);
    fb_rect(151, 117, 8, 2, t->accent); fb_rect(157, 111, 2, 8, t->accent);

    fb_sprite(tx - 13, 15, SPR_SNAKE_LOGO, 8, 8, t->food);
    fb_sprite(tx + tw + 5, 15, SPR_CROWN, 8, 8, t->accent);
    fb_text_big(tx + 1, 13, "SNAKE", t->obst, 4);
    fb_text_big(tx, 12, "SNAKE", t->wall, 4);

    text_center(35, "OVERDRIVE // RV32I EDITION", t->accent, 1);
    text_center(42, NAMA_KELOMPOK, t->gray, 1);

    for (r = 0; r < MENU_ROWS; r++) menu_row_draw(g, r);

    fb_rect(16, 91, 128, 11, t->bg2);
    fb_frame(16, 91, 128, 11, t->deco);
    fb_text(21, 94, MODE_NAMA[g->optMode], t->accent);
    fb_text(74, 94, "SPD:", t->text);
    fb_text(92, 94, SPEED_NAMA[g->optSpeed], t->food);
}

static void setup_screen_draw(const game_t *g) {
    const theme_t *t = TH();
    int r;
    fb_clear(t->bg);
    fb_frame(2, 2, 156, 116, t->wall);
    text_center(6, "GAME SETTINGS", t->wall, 2);
    fb_rect(14, 19, 132, 1, t->deco);
    for (r = 0; r < SETUP_ROWS; r++) setup_row_draw(g, r);
}

#ifdef GAME_PROFILE   /* build pengukuran (game_profile): layar GUIDE tidak diukur, hemat memori */
static void guide_screen_draw(const game_t *g) { (void)g; }
#else
static void guide_screen_draw(const game_t *g) {
    const theme_t *t = TH();
    fb_clear(t->bg);
    fb_frame(2, 2, 156, 116, t->wall);

    text_center(7, "HOW TO PLAY", t->accent, 1);
    fb_rect(10, 15, 140, 1, t->deco);

    fb_text(10, 19, "CONTROLS & OVERDRIVE:", t->wall);
    fb_text(10, 27, "P1: WASD  P2: ARROWS  PAUSE: P", t->text);
    fb_text(10, 35, "SPACE: BOOST (3 FRUITS)", t->accent);

    fb_text(10, 45, "FRUITS:", t->wall);
    draw_fruit_sprite(12, 53, 0, g->theme, 1); fb_text(20, 53, "APPLE 10", t->text);
    draw_fruit_sprite(82, 53, 1, g->theme, 1); fb_text(90, 53, "CHERRY 15", t->text);
    draw_fruit_sprite(12, 61, 2, g->theme, 1); fb_text(20, 61, "GRAPE 20", t->text);
    draw_fruit_sprite(82, 61, 3, g->theme, 1); fb_text(90, 61, "STAR 25", t->text);

    fb_text(10, 71, "BOOSTERS:", t->wall);
    draw_powerup_sprite(12,  79, PU_GANDA,  1); fb_text(19,  79, "2X",    t->accent);
    draw_powerup_sprite(46,  79, PU_HANTU,  1); fb_text(53,  79, "GHOST", t->text);
    draw_powerup_sprite(96,  79, PU_LAMBAT, 1); fb_text(103, 79, "SLOW",  t->text);

    fb_text(10, 89, "FINAL BOSS (STAGE 5):", t->wall);
    fb_text(10, 96, "BODY=CUT TAIL  HEAD=-1 LIFE", t->food);
    text_center(107, "ENTER/ESC: BACK", t->gray, 1);
}
#endif

/* ------------------ entitas BOS: MEGA PAC-MAN ---------------------- */
static void boss_update_leds(const game_t *g) {
    unsigned short hpBits = (g->boss.hp > 0)
        ? (unsigned short)((1u << ((g->boss.hp + 7) >> 3)) - 1u)
        : 0;
    unsigned short lifeBits = 0;
    if (g->bossLives >= 1) lifeBits |= (1u << 13);
    if (g->bossLives >= 2) lifeBits |= (1u << 14);
    if (g->bossLives >= 3) lifeBits |= (1u << 15);
    led_set(hpBits | lifeBits);
}

static void boss_init(game_t *g) {
    boss_t *b = &g->boss;
    int i;
    b->active     = g->bossFight;
    b->gx         = 18;
    b->gy         = 2;
    b->dirX       = 1;
    b->hp         = BOSS_MAX_HP;
    b->maxHp      = BOSS_MAX_HP;
    b->phase      = 1;
    b->moveTick   = 0;
    b->atkTick    = 0;
    b->dashState  = 0;
    b->dashTimer  = 0;
    b->dashCol    = 18;
    b->flashT     = 0;
    b->frightT    = 0;
    b->lastWarnOn = -1;
    for (i = 0; i < MAX_PROJ; i++) g->proj[i].active = 0;
}

static void boss_erase(const game_t *g) {
    int r, c;
    if (!g->boss.active) return;
    for (r = 0; r < 3; r++)
        for (c = 0; c < 3; c++)
            restore_cell(g, g->boss.gx + c, g->boss.gy + r);
}

static void boss_draw(const game_t *g) {
    const boss_t *b = &g->boss;
    int px, py, chomp;
    unsigned char bodyCol, eyeCol, bgCol;
    if (!b->active) return;

    px = b->gx << 2;
    py = AY0 + (b->gy << 2);
    bgCol = TH()->bg;
    chomp = (frame_count() & 8) != 0;

    if (b->flashT > 0) {
        bodyCol = 0xFF; eyeCol = 0xE0;
    } else if (b->frightT > 0) {
        /* Mode Frightened ala Pac-Man: biru, kedip putih saat mau habis */
        bodyCol = (b->frightT < 60 && (frame_count() & 4)) ? 0xFF : 0x1F;
        eyeCol  = 0xFF;
    } else if (b->phase == 3) {
        bodyCol = 0xE0; eyeCol = 0xFC;   /* Overdrive Red Pac-Man  */
    } else if (b->phase == 2) {
        bodyCol = 0xF0; eyeCol = 0x00;   /* Rage Orange Pac-Man    */
    } else {
        bodyCol = 0xFC; eyeCol = 0x00;   /* Classic Yellow Pac-Man */
    }

    /* Siluet bulat 12x12 hanya dengan 3 fb_rect (sangat cepat di RV32I) */
    fb_rect(px + 3, py,     6, 12, bodyCol);
    fb_rect(px + 1, py + 1, 10, 10, bodyCol);
    fb_rect(px,     py + 2, 12, 8,  bodyCol);

    if (b->frightT > 0) {
        /* Wajah ketakutan (2 mata + mulut zig-zag) */
        fb_rect(px + 3, py + 3, 2, 2, eyeCol);
        fb_rect(px + 7, py + 3, 2, 2, eyeCol);
        fb_pixel(px + 2, py + 8, eyeCol); fb_pixel(px + 4, py + 7, eyeCol);
        fb_pixel(px + 6, py + 8, eyeCol); fb_pixel(px + 8, py + 7, eyeCol);
        fb_pixel(px + 10, py + 8, eyeCol);
        return;
    }

    /* Animasi mulut chomp sesuai arah gerak / dash */
    if (b->dashState == 2) {
        if (chomp) {
            fb_rect(px + 5, py + 6, 2, 6, bgCol);
            fb_rect(px + 3, py + 9, 6, 3, bgCol);
            fb_rect(px + 2, py + 11, 8, 1, bgCol);
        } else {
            fb_rect(px + 5, py + 7, 2, 5, bgCol);
        }
        fb_rect(px + 3, py + 3, 2, 2, eyeCol);
        fb_rect(px + 7, py + 3, 2, 2, eyeCol);
    } else if (b->dirX > 0) {
        if (chomp) {
            fb_rect(px + 6, py + 5, 6, 2, bgCol);
            fb_rect(px + 9, py + 3, 3, 6, bgCol);
            fb_rect(px + 11, py + 2, 1, 8, bgCol);
        } else {
            fb_rect(px + 7, py + 5, 5, 2, bgCol);
        }
        fb_rect(px + 5, py + 2, 2, 2, eyeCol);
    } else {
        if (chomp) {
            fb_rect(px, py + 5, 6, 2, bgCol);
            fb_rect(px, py + 3, 3, 6, bgCol);
            fb_rect(px, py + 2, 1, 8, bgCol);
        } else {
            fb_rect(px, py + 5, 5, 2, bgCol);
        }
        fb_rect(px + 5, py + 2, 2, 2, eyeCol);
    }
}

/* Potong badan ular dari segmen hitK ke belakang (mekanik ekor copot) */
static void snake_cut_body(game_t *g, int si, int hitK) {
    snake_t *sn = &g->sn[si];
    int k;
    unsigned char hc, bc, sc, dc;
    if (!sn->alive || hitK < 1 || hitK >= sn->len) return;

    for (k = hitK; k < sn->len; k++) {
        int idx = (sn->head - 1 - k) & SNAKE_MASK;
        int sx = sn->body[idx].x, sy = sn->body[idx].y;
        if (!boss_hit_cell(g, sx, sy)) {
            restore_cell(g, sx, sy);
        }
        if (k == hitK || k == sn->len - 1) {
        }
    }
    sn->len = hitK;
    sn->grow = 0;

    if (sn->len >= 2) {
        int tailIdx = (sn->head - sn->len) & SNAKE_MASK;
        int prevIdx = (tailIdx + 1) & SNAKE_MASK;
        snake_color(si, &hc, &bc, &sc, &dc);
        draw_snake_tail(sn->body[tailIdx].x, sn->body[tailIdx].y,
                        sn->body[prevIdx].x, sn->body[prevIdx].y, bc, dc);
    }
    sfx(SFX_SELECT);
}

/* Kurangi 1 nyawa di Boss Mode; jika masih tersisa, kebal berkedip 2 detik */
static void boss_lose_life(game_t *g, int respawn) {
    snake_t *sn = &g->sn[0];
    sfx(SFX_DIE);

    if (g->bossLives > 0) g->bossLives--;
    g->hudDirty = 1;
    boss_update_leds(g);

    if (g->bossLives <= 0) {
        int k;
        sn->alive = 0;
        for (k = 0; k < sn->len; k++) {
            int idx = (sn->head - 1 - k) & SNAKE_MASK;
            if (!boss_hit_cell(g, sn->body[idx].x, sn->body[idx].y)) {
                restore_cell(g, sn->body[idx].x, sn->body[idx].y);
            }
        }
        if (sn->score > g->best) g->best = sn->score;
        g->state = ST_GAMEOVER;
        g->endRow = 0;
        g->endDirty = 1;
        score_show(sn->score > 99 ? 99 : sn->score, g->boss.hp);
        return;
    }

    g->invulnT = T_INVULN;
    if (respawn) {
        int k, i, keepLen = sn->len;
        if (keepLen < 4) keepLen = 4;
        if (keepLen > 8) keepLen = 8;
        for (k = 0; k < sn->len; k++) {
            int idx = (sn->head - 1 - k) & SNAKE_MASK;
            if (!boss_hit_cell(g, sn->body[idx].x, sn->body[idx].y)) {
                restore_cell(g, sn->body[idx].x, sn->body[idx].y);
            }
        }
        sn->head = keepLen;
        sn->len  = keepLen;
        sn->grow = 0;
        sn->dirX = 1;
        sn->dirY = 0;
        sn->pend = 0;
        for (i = 0; i < keepLen; i++) {
            sn->body[i].x = (unsigned char)(6 + i);
            sn->body[i].y = 22;
        }
        for (i = 0; i < MAX_PROJ; i++) {
            if (g->proj[i].active && !g->proj[i].fromPlayer && g->proj[i].gy >= 18) {
                if (!boss_hit_cell(g, g->proj[i].gx, g->proj[i].gy)) {
                    restore_cell(g, g->proj[i].gx, g->proj[i].gy);
                }
                g->proj[i].active = 0;
            }
        }
    }
    redraw_snakes_only(g);
    if (g->boss.active) boss_draw(g);
}

static void spawn_projectile(game_t *g, int gx, int gy, int dx, int dy, int fromPlayer) {
    int i;
    if (gx < 1 || gx >= GW - 1 || gy < 1 || gy >= GH - 1) return;
    for (i = 0; i < MAX_PROJ; i++) {
        if (!g->proj[i].active) {
            g->proj[i].active     = 1;
            g->proj[i].gx         = gx;
            g->proj[i].gy         = gy;
            g->proj[i].dx         = dx;
            g->proj[i].dy         = dy;
            g->proj[i].fromPlayer = fromPlayer;
            g->proj[i].tick       = 0;
            return;
        }
    }
}

static void boss_update(game_t *g) {
    boss_t *b = &g->boss;
    int i, k;
    if (!b->active || g->state != ST_PLAY) return;

    if (b->flashT > 0) {
        b->flashT--;
        if (b->flashT == 0) boss_draw(g);
    }
    if (b->frightT > 0) {
        b->frightT--;
        if (b->frightT == 0) {
            g->hudDirty = 1;
            boss_draw(g);
        } else if (b->frightT < 60 && ((b->frightT & 3) == 0)) {
            boss_draw(g);
        }
    }

    if (b->hp <= 32)      b->phase = 3;
    else if (b->hp <= 64) b->phase = 2;
    else                  b->phase = 1;

    if (b->dashState == 0) {
        int spd = (b->phase == 1) ? 5 : (b->phase == 2 ? 4 : 3);
        if (g->lambatT > 0) spd += 3;
        if (b->frightT > 0) spd += 2;
        b->moveTick++;
        if (b->moveTick >= spd) {
            b->moveTick = 0;
            boss_erase(g);
            b->gx += b->dirX;
            if (b->gx <= 2) { b->gx = 2; b->dirX = 1; }
            if (b->gx >= GW - 5) { b->gx = GW - 5; b->dirX = -1; }
            boss_draw(g);
        }

        b->atkTick++;
        if (b->phase == 1 && b->atkTick >= 60) {
            b->atkTick = 0;
            spawn_projectile(g, b->gx + 1, b->gy + 3, 0, 1, 0);
        } else if (b->phase == 2 && b->atkTick >= 54) {
            b->atkTick = 0;
            spawn_projectile(g, b->gx + 1, b->gy + 3, 0, 1, 0);
            spawn_projectile(g, b->gx,     b->gy + 3, -1, 1, 0);
            spawn_projectile(g, b->gx + 2, b->gy + 3,  1, 1, 0);
        } else if (b->phase == 3 && b->atkTick >= 78) {
            int hi = (g->sn[0].head - 1) & SNAKE_MASK;
            b->atkTick = 0;
            b->dashState = 1;
            b->dashTimer = 45;
            b->lastWarnOn = -1;
            b->dashCol = g->sn[0].body[hi].x - 1;
            if (b->dashCol < 2) b->dashCol = 2;
            if (b->dashCol > GW - 5) b->dashCol = GW - 5;
        }
    } else if (b->dashState == 1) {
        /* Warning Dash Fase 3 Anti-Lag: gambar 2 garis tepi hanya saat state kedip berubah */
        int r, warnOn;
        b->dashTimer--;
        warnOn = (b->dashTimer >> 2) & 1;
        if (warnOn != b->lastWarnOn) {
            b->lastWarnOn = warnOn;
            for (r = b->gy + 3; r < GH - 1; r++) {
                if (!on_snake(g, b->dashCol, r)) {
                    if (warnOn) draw_cell(b->dashCol, r, 0xE0);
                    else        restore_cell(g, b->dashCol, r);
                }
                if (!on_snake(g, b->dashCol + 2, r)) {
                    if (warnOn) draw_cell(b->dashCol + 2, r, 0xE0);
                    else        restore_cell(g, b->dashCol + 2, r);
                }
            }
        }
        if (b->dashTimer <= 0) {
            for (r = b->gy + 3; r < GH - 1; r++) {
                if (!on_snake(g, b->dashCol, r))     restore_cell(g, b->dashCol, r);
                if (!on_snake(g, b->dashCol + 2, r)) restore_cell(g, b->dashCol + 2, r);
            }
            b->lastWarnOn = -1;
            boss_erase(g);
            b->gx = b->dashCol;
            boss_draw(g);
            b->dashState = 2;
        }
    } else if (b->dashState == 2) {
        int dashSpd = (g->lambatT > 0 || b->frightT > 0) ? 3 : 2;
        b->moveTick++;
        if (b->moveTick >= dashSpd) {
            b->moveTick = 0;
            boss_erase(g);
            b->gy += 2;
            if (b->gy >= GH - 5) {
                b->gy = GH - 5;
                b->dashState = 3;
            }
            boss_draw(g);
            if (boss_hit_cell(g, g->food.x, g->food.y)) {
                b->hp += 8;
                if (b->hp > BOSS_MAX_HP) b->hp = BOSS_MAX_HP;
                g->hudDirty = 1;
                boss_update_leds(g);
                score_show(g->sn[0].score > 99 ? 99 : g->sn[0].score, b->hp);
                sfx(SFX_EAT);
                spawn_food_and_power(g);
            }
        }
    } else if (b->dashState == 3) {
        b->moveTick++;
        if (b->moveTick >= 2) {
            b->moveTick = 0;
            boss_erase(g);
            b->gy -= 2;
            if (b->gy <= 2) {
                b->gy = 2;
                b->dashState = 0;
            }
            boss_draw(g);
        }
    }

    /* Cek tabrakan badan BOS terhadap ular: kepala = -1 nyawa, badan = ekor copot */
    if (g->hantuT == 0 && g->invulnT == 0 && g->sn[0].alive) {
        const snake_t *sn = &g->sn[0];
        int hi = (sn->head - 1) & SNAKE_MASK;
        if (boss_hit_cell(g, sn->body[hi].x, sn->body[hi].y)) {
            boss_lose_life(g, 0);
            if (g->state != ST_PLAY) return;
        } else {
            for (k = 1; k < sn->len; k++) {
                int idx = (sn->head - 1 - k) & SNAKE_MASK;
                if (boss_hit_cell(g, sn->body[idx].x, sn->body[idx].y)) {
                    snake_cut_body(g, 0, k);
                    boss_draw(g);
                    break;
                }
            }
        }
    }

    for (i = 0; i < MAX_PROJ; i++) {
        proj_t *pr = &g->proj[i];
        int spd;
        if (!pr->active) continue;
        spd = pr->fromPlayer ? 1 : (g->lambatT > 0 ? 5 : 3);
        pr->tick++;
        if (pr->tick < spd) continue;
        pr->tick = 0;

        if (!on_snake(g, pr->gx, pr->gy) && !boss_hit_cell(g, pr->gx, pr->gy)) {
            restore_cell(g, pr->gx, pr->gy);
        }

        if (pr->fromPlayer && b->active) {
            int tx = b->gx + 1, ty = b->gy + 1;
            pr->dx = (pr->gx < tx) ? 1 : (pr->gx > tx ? -1 : 0);
            pr->dy = (pr->gy > ty) ? -1 : (pr->gy < ty ? 1 : 0);
        }

        pr->gx += pr->dx;
        pr->gy += pr->dy;

        if (pr->gx < 1 || pr->gx >= GW - 1 || pr->gy < 1 || pr->gy >= GH - 1) {
            pr->active = 0;
            continue;
        }

        if (pr->fromPlayer) {
            if (boss_hit_cell(g, pr->gx, pr->gy)) {
                int dmg = BOSS_DMG;
                if (g->gandaT > 0 || b->frightT > 0) dmg <<= 1; /* 2x damage! */
                pr->active = 0;
                b->hp -= dmg;
                b->flashT = 8;
                g->sn[0].score += 1;
                if (g->sn[0].score > g->best) g->best = g->sn[0].score;
                sfx(SFX_POWER);
                g->hudDirty = 1;
                if (b->hp <= 0) {
                    b->hp = 0;
                    b->active = 0;
                    boss_erase(g);
                    g->sn[0].score += 5;
                    if (g->sn[0].score > g->best) g->best = g->sn[0].score;
                    score_show(g->sn[0].score > 99 ? 99 : g->sn[0].score, 0);
                    led_set(0xFFFF);
                    g->state = ST_WIN;
                    g->winner = 0;
                    g->endRow = 0;
                    g->endDirty = 1;
                    sfx(SFX_WIN);
                    return;
                }
                boss_update_leds(g);
                score_show(g->sn[0].score > 99 ? 99 : g->sn[0].score, b->hp);
                boss_draw(g);
                continue;
            }
            if (!on_snake(g, pr->gx, pr->gy)) {
                draw_cell(pr->gx, pr->gy, (g->gandaT > 0 || b->frightT > 0) ? 0xFC : 0x1F);
            }
        } else {
            /* Peluru Bos kena ular: kepala = -1 nyawa, badan/ekor = copot! */
            if (g->hantuT == 0 && g->invulnT == 0) {
                int hitK = snake_hit_segment(g, 0, pr->gx, pr->gy);
                if (hitK == 0) {
                    pr->active = 0;
                    boss_lose_life(g, 0);
                    if (g->state != ST_PLAY) return;
                    continue;
                } else if (hitK >= 1) {
                    pr->active = 0;
                    snake_cut_body(g, 0, hitK);
                    continue;
                }
            }
            if (!on_snake(g, pr->gx, pr->gy) && !boss_hit_cell(g, pr->gx, pr->gy)) {
                draw_cell(pr->gx, pr->gy, 0xE3);
            }
        }
    }
}

/* ------------------------ layar permainan ------------------------- */
static void scene_screen_draw(const game_t *g) {
    const theme_t *t = TH();
    int r, c, i;

    fb_rect(0, 0, 160, HUD_H, t->bg);
    hud_draw(g);

    for (r = 0; r < GH; r++) {
        for (c = 0; c < GW; c++) {
            draw_cell(c, r, arena_bg_color(c, r));
        }
    }

    for (i = 0; i < 8; i++)
        fb_pixel((DECO_PTS[i].x << 2) + 1, AY0 + (DECO_PTS[i].y << 2) + 1, t->deco);

    if (!g->wrap) {                             /* tembok = sel pinggir penuh (tabrakan pas) */
        fb_rect(0, AY0, 160, CELL, t->wall);
        fb_rect(0, AY0 + (GH - 1) * CELL, 160, CELL, t->wall);
        fb_rect(0, AY0, CELL, GH * CELL, t->wall);
        fb_rect((GW - 1) * CELL, AY0, CELL, GH * CELL, t->wall);
    }

    if (!g->bossFight) {
        for (i = 0; i < MAP_N[g->map]; i++) {
            const unsigned char *rc = MAP_RECTS[g->map][i];
            for (r = 0; r < rc[3]; r++)
                for (c = 0; c < rc[2]; c++)
                    draw_cell(rc[0] + c, rc[1] + r, t->obst);
        }
    }

    redraw_snakes_only(g);

    draw_fruit_cell(g, g->food.x, g->food.y, 1);
    if (g->puKind != PU_NONE && g->puTimer > 0) {
        draw_powerup_cell(g, g->puCell.x, g->puCell.y, 1);
    }
    if (g->boss.active) boss_draw(g);
}

static void pause_screen_draw(void) {
    const theme_t *t = TH();
    fb_rect(34, 34, 92, 52, t->bg);
    fb_frame(34, 34, 92, 52, t->wall);
    fb_frame(36, 36, 88, 48, t->accent);
    text_center(43, "PAUSED", t->text, 2);
    text_center(68, "P:RESUME  ESC:MENU", t->gray, 1);
}

static void end_screen_draw(const game_t *g) {
    const theme_t *t = TH();
    int win = (g->state == ST_WIN);
    unsigned char tc = win ? SKIN[0].head : 0xE0;
    int r;

    hud_draw(g);
    fb_rect(24, 20, 112, 80, t->bg);
    fb_frame(24, 20, 112, 80, tc);
    fb_frame(26, 22, 108, 76, t->wall);

    if (g->bossFight) {
        text_center(28, win ? "BOSS SLAIN!" : "DEFEATED", tc, 2);
        fb_text(42, 48, "SCORE:", t->text); fb_number(78, 48, g->sn[0].score, t->food);
        fb_text(42, 58, "BEST :", t->accent); fb_number(78, 58, g->best, t->accent);
    } else if (g->numPlayers == 2) {
        unsigned char c1, b1, s1, d1, c2, b2, s2, d2;
        const char *p2lab = "P2 :";
        const char *wtxt  = (g->winner == 0) ? "P1 WINS!" :
                            (g->winner == 1 ? "P2 WINS!" : "DRAW!");
        text_center(28, wtxt, tc, 2);
        snake_color(0, &c1, &b1, &s1, &d1); snake_color(1, &c2, &b2, &s2, &d2);
        fb_text(46, 48, "P1 :", t->text); fb_number(74, 48, g->sn[0].score, c1);
        fb_text(46, 58, p2lab, t->text);  fb_number(74, 58, g->sn[1].score, c2);
    } else {
        text_center(28, win ? "YOU WIN!" : "GAME OVER", tc, 2);
        fb_text(44, 48, "SCORE:", t->text); fb_number(80, 48, g->sn[0].score, t->text);
        fb_text(44, 58, "BEST :", t->accent); fb_number(80, 58, g->best, t->accent);
    }

    for (r = 0; r < 2; r++) {
        const char *lab = r == 0 ? "PLAY AGAIN" : "MAIN MENU";
        int y = 74 + r * 10;
        int w = fb_text_width(lab, 1);
        text_center(y, lab, r == g->endRow ? t->accent : t->text, 1);
        if (r == g->endRow) draw_marker(((160 - w) >> 1) - 8, y, t->accent);
    }
}

/* --------------------------- logika ular -------------------------- */
static void snake_die(game_t *g, int si) {
    snake_t *sn = &g->sn[si];
    int k;
    sn->alive = 0;
    sfx(SFX_DIE);
    for (k = 0; k < sn->len; k++) {
        int idx = (sn->head - 1 - k) & SNAKE_MASK;
        restore_cell(g, sn->body[idx].x, sn->body[idx].y);
    }
    if (g->numPlayers == 1) {
        if (sn->score > g->best) g->best = sn->score;
        g->state = ST_GAMEOVER;
        g->winner = -1;
        g->endRow = 0;
        g->endDirty = 1;
        score_show(sn->score > 99 ? 99 : sn->score, g->best > 99 ? 99 : g->best);
    } else {
        int other = 1 - si;
        if (g->sn[other].alive) {
            g->sn[other].score += 5;
            g->winner = other;
            g->state = ST_WIN;
            g->endRow = 0;
            g->endDirty = 1;
            sfx(SFX_WIN);
        } else {
            g->winner = g->sn[0].score > g->sn[1].score ? 0 :
                        (g->sn[1].score > g->sn[0].score ? 1 : -1);
            g->state = ST_GAMEOVER;
            g->endRow = 0;
            g->endDirty = 1;
        }
        score_show(g->sn[0].score > 99 ? 99 : g->sn[0].score,
                   g->sn[1].score > 99 ? 99 : g->sn[1].score);
    }
}

static void snake_step(game_t *g, int si) {
    snake_t *sn = &g->sn[si];
    int nx, ny, k, tailIdx, ate, puGot;
    cell_t oldTail, oldHead;
    unsigned char hc, bc, sc, dc;

    snake_color(si, &hc, &bc, &sc, &dc);

    if (sn->pend) {
        sn->dirX = sn->pdx; sn->dirY = sn->pdy; sn->pend = 0;
    }
    nx = sn->body[(sn->head - 1) & SNAKE_MASK].x + sn->dirX;
    ny = sn->body[(sn->head - 1) & SNAKE_MASK].y + sn->dirY;

    if (g->wrap || g->hantuT > 0 || (si == 0 && g->invulnT > 0)) {
        if (nx < 0) nx = GW - 1; else if (nx >= GW) nx = 0;
        if (ny < 0) ny = GH - 1; else if (ny >= GH) ny = 0;
    } else if (nx < 1 || nx > GW - 2 || ny < 1 || ny > GH - 2) {
        if (g->bossFight && si == 0) boss_lose_life(g, 1);
        else                                  snake_die(g, si);
        return;
    }

    if (g->hantuT == 0 && !(si == 0 && g->invulnT > 0)) {
        if (obst_hit(nx, ny) || boss_hit_cell(g, nx, ny)) {
            if (g->bossFight && si == 0) boss_lose_life(g, 1);
            else                                  snake_die(g, si);
            return;
        }
        for (k = 0; k < sn->len; k++) {
            int idx = (sn->head - 1 - k) & SNAKE_MASK;
            if (k == sn->len - 1 && sn->grow == 0) continue;
            if (sn->body[idx].x == nx && sn->body[idx].y == ny) {
                if (g->bossFight && si == 0) boss_lose_life(g, 1);
                else                                  snake_die(g, si);
                return;
            }
        }
        {
            int j;
            for (j = 0; j < g->numPlayers; j++) {
                const snake_t *os = &g->sn[j];
                if (j == si || !os->alive) continue;
                for (k = 0; k < os->len; k++) {
                    int idx = (os->head - 1 - k) & SNAKE_MASK;
                    if (os->body[idx].x == nx && os->body[idx].y == ny) {
                        snake_die(g, si);
                        return;
                    }
                }
            }
        }
    }

    tailIdx = (sn->head - sn->len) & SNAKE_MASK;
    oldTail = sn->body[tailIdx];
    oldHead = sn->body[(sn->head - 1) & SNAKE_MASK];
    sn->body[sn->head].x = (unsigned char)nx;
    sn->body[sn->head].y = (unsigned char)ny;
    sn->head = (sn->head + 1) & SNAKE_MASK;

    ate   = (nx == g->food.x && ny == g->food.y);
    puGot = (g->puKind != PU_NONE && g->puTimer > 0 &&
             nx == g->puCell.x && ny == g->puCell.y);

    if (sn->grow > 0) {
        if (sn->len < SNAKE_MAX) sn->len++;
        sn->grow--;
    } else {
        if (!boss_hit_cell(g, oldTail.x, oldTail.y)) {
            restore_cell(g, oldTail.x, oldTail.y);
            /* Jejak partikel turbo saat Overdrive aktif */
            if (si == 0 && g->boostT > 0 && (g->boostT & 2)) {
            }
        }
    }

    /* Aman untuk panjang ular 1, 2, hingga 64 (saat ekor terpotong habis) */
    if (sn->len >= 2) {
        int newTailIdx  = (sn->head - sn->len) & SNAKE_MASK;
        int prevTailIdx = (newTailIdx + 1) & SNAKE_MASK;
        if (sn->len >= 3) {
            draw_snake_seg(oldHead.x, oldHead.y, sn->len, bc, sc, dc);
        }
        draw_snake_tail(sn->body[newTailIdx].x, sn->body[newTailIdx].y,
                        sn->body[prevTailIdx].x, sn->body[prevTailIdx].y, bc, dc);
    }
    draw_snake_head(nx, ny, sn->dirX, sn->dirY, hc, sc, dc);

    if (puGot) {
        if (g->puKind == PU_GANDA)  g->gandaT  = T_GANDA;
        if (g->puKind == PU_HANTU)  { g->hantuT = T_HANTU; redraw_snakes_only(g); }
        if (g->puKind == PU_LAMBAT) g->lambatT = T_LAMBAT;
        g->puKind = PU_NONE;
        g->puTimer = 0;
        g->hudDirty = 1;
        sfx(SFX_POWER);
    }

    if (ate) {
        int pts = BUAH_PTS[g->fruit];
        if (g->gandaT > 0) pts += pts;
        sn->score += pts;
        g->foods++;
        sn->grow++;
        if (si == 0 && g->boostCharge < 3) g->boostCharge++;
        sfx(SFX_EAT);

        if (g->bossFight && g->boss.active) {
            spawn_projectile(g, nx, ny - 1, 0, -1, 1);
            if (g->gandaT > 0) spawn_projectile(g, nx + 1, ny - 1, 0, -1, 1);
        }

        if (g->numPlayers == 1 && sn->score > g->best) g->best = sn->score;
        g->hudDirty = 1;

        if (g->bossFight) {
            score_show(sn->score > 99 ? 99 : sn->score, g->boss.hp);
        } else if (g->numPlayers == 2) {
            score_show(g->sn[0].score > 99 ? 99 : g->sn[0].score,
                       g->sn[1].score > 99 ? 99 : g->sn[1].score);
        } else {
            score_show(sn->score > 99 ? 99 : sn->score, g->best > 99 ? 99 : g->best);
        }

        if (!g->bossFight) {
            int total = g->sn[0].score + (g->numPlayers == 2 ? g->sn[1].score : 0);
            int stageReq = (g->numPlayers == 2) ? (STAGE_PTS << 1) : STAGE_PTS;
            if (g->endless || g->numPlayers == 2) {
                if ((g->endless && sn->score >= 99) ||       /* ENDLESS: skor 99 = selesai (batas 7-segment) */
                    (!g->endless && sn->score >= 60)) {
                    g->state = ST_WIN;
                    g->winner = (g->numPlayers == 2) ? si : -1;
                    g->endRow = 0;
                    g->endDirty = 1;
                    sfx(SFX_WIN);
                    return;
                }
                if (total - g->stageBase >= stageReq && g->speedLvl < STAGE_MAX - 1) {
                    g->stageBase = total;
                    g->speedLvl++;
                    if (g->optSpeed == SPD_AUTO) {
                        g->moveEvery = SPEED_START - g->speedLvl;
                        if (g->moveEvery < SPEED_MIN) g->moveEvery = SPEED_MIN;
                    }
                    led_set((1 << (g->speedLvl + 1)) - 1);
                    g->hudDirty = 1;
                }
            } else if (total - g->stageBase >= STAGE_PTS) {
                stage_advance(g);            /* stage 5 = FINAL BOSS */
                return;
            }
        }
        spawn_food_and_power(g);
    }
}

static void spawn_food_and_power(game_t *g) {
    int t_, fx = -1, fy = -1;
    int x0 = xmin_of(g), x1 = xmax_of(g), y0 = ymin_of(g), y1 = ymax_of(g);

    for (t_ = 0; t_ < 400; t_++) {
        fx = rand_range(x0, x1);
        fy = rand_range(y0, y1);
        if (cell_free(g, fx, fy)) break;
    }
    if (t_ == 400) {
        for (fy = y0; fy <= y1; fy++)
            for (fx = x0; fx <= x1; fx++)
                if (cell_free(g, fx, fy)) goto found;
        g->state = ST_WIN;
        g->endRow = 0;
        g->endDirty = 1;
        return;
    found: ;
    }
    g->food.x = (unsigned char)fx;
    g->food.y = (unsigned char)fy;
    g->fruit = (fx + fy) & 3;
    g->lastFruitPulse = -1;
    g->hudDirty = 1;
    draw_fruit_cell(g, fx, fy, 1);

    if (g->puKind == PU_NONE && g->puTimer == 0 && (rand16() & 127) < 40) {
        for (t_ = 0; t_ < 300; t_++) {
            fx = rand_range(x0, x1);
            fy = rand_range(y0, y1);
            if (cell_free(g, fx, fy)) break;
        }
        if (t_ < 300) {
            int r3;
            do { r3 = (int)(rand16() & 3); } while (r3 == 3);
            g->puKind = (pu_t)(1 + r3);
            g->puCell.x = (unsigned char)fx;
            g->puCell.y = (unsigned char)fy;
            g->puTimer = PU_LIFETIME;
            g->lastPuPulse = -1;
            draw_powerup_cell(g, fx, fy, 1);
        }
    }
}

static void snakes_reset(game_t *g, int revive) {
    snake_t *s1 = &g->sn[0], *s2 = &g->sn[1];
    int two = (g->optMode == GM_2P);
    int i;
    s1->head = 4; s1->len = 4; s1->grow = 0; s1->alive = 1;
    s1->dirX = 1; s1->dirY = 0; s1->pend = 0;
    for (i = 0; i < 4; i++) {
        s1->body[i].x = (unsigned char)(7 + i);
        /* Baris 16 (py=72) bersih dari rintangan di semua peta & tampil di bawah banner transisi */
        s1->body[i].y = (unsigned char)(two ? 7 : (g->bossFight ? 22 : 16));
    }
    s2->head = 4; s2->len = 4; s2->grow = 0;
    s2->alive = two ? (revive ? 1 : s2->alive) : 0;
    s2->dirX = -1; s2->dirY = 0; s2->pend = 0;
    for (i = 0; i < 4; i++) {
        s2->body[i].x = (unsigned char)(32 - i);
        s2->body[i].y = 21;
    }
}

static void initial_food(game_t *g) {
    int t_, fx = 20, fy = 16;
    int x0 = xmin_of(g), x1 = xmax_of(g), y0 = ymin_of(g), y1 = ymax_of(g);
    for (t_ = 0; t_ < 400; t_++) {
        fx = rand_range(x0, x1);
        fy = rand_range(y0, y1);
        if (cell_free(g, fx, fy)) break;
    }
    g->food.x = (unsigned char)fx;
    g->food.y = (unsigned char)fy;
    g->fruit = (fx + fy) & 3;
}

static void stage_advance(game_t *g) {
    g->stage++;
    g->bossFight = (g->stage >= STAGE_MAX);          /* stage 5 = FINAL BOSS */
    g->map = g->bossFight ? 0 : ((g->optMap + g->stage - 1) & 3);
    g->wrap = g->bossFight ? 0 : g->optWrap;
    g->speedLvl = g->stage - 1;
    if (g->optSpeed == SPD_AUTO) {
        g->moveEvery = SPEED_START - (g->stage - 1);
        if (g->moveEvery < SPEED_MIN) g->moveEvery = SPEED_MIN;
    } else {
        g->moveEvery = SPEED_FRAMES[g->optSpeed];
    }
    snakes_reset(g, 0);
    g->stageBase = g->sn[0].score + (g->numPlayers == 2 ? g->sn[1].score : 0);
    g->puKind = PU_NONE; g->puTimer = 0;
    g->gandaT = g->hantuT = g->lambatT = 0;
    g->boostT = 0;
    g->invulnT = 0;
    g->moveTick = 0;
    g->bannerT = T_BANNER;
    g->bannerDrawn = 0;
    g->lastBannerSec = -1;
    g->lastBannerBarW = -1;
    g->lastFruitPulse = -1;
    g->lastPuPulse = -1;
    g->lastBoostAnim = -1;
    g->sceneDirty = 1; g->hudDirty = 0;
    sfx(SFX_POWER);
    g->bossLives = BOSS_LIVES;
    boss_init(g);
    if (g->bossFight) {
        boss_update_leds(g);
        score_show(g->sn[0].score > 99 ? 99 : g->sn[0].score, BOSS_MAX_HP);
    } else {
        led_set((1 << (g->speedLvl + 1)) - 1);
    }
    initial_food(g);
}

/* ---------------------------- mulai main -------------------------- */
static void play_start(game_t *g) {
    snake_t *s1 = &g->sn[0], *s2 = &g->sn[1];
    g->opt2P          = (g->optMode == GM_2P);
    g->numPlayers     = g->opt2P ? 2 : 1;
    g->bossFight      = 0;
    g->wrap           = g->optWrap;
    g->theme          = g->optTheme;
    g->map            = g->optMap;
    g->state          = ST_PLAY;
    g->winner         = -1;
    g->foods          = 0;
    g->stage          = 1;
    g->endless        = g->optEndless;
    g->stageBase      = 0;
    g->bannerT        = 0;
    g->bannerDrawn    = 0;
    g->lastBannerSec  = -1;
    g->lastBannerBarW = -1;
    g->moveEvery      = SPEED_FRAMES[g->optSpeed];
    g->moveTick       = 0;
    g->speedLvl       = (g->optSpeed == SPD_AUTO) ? 0 : g->optSpeed;
    g->gandaT = g->hantuT = g->lambatT = 0;
    g->boostCharge    = 0;
    g->boostT         = 0;
    g->bossLives      = BOSS_LIVES;
    g->invulnT        = 0;
    g->lastFruitPulse = -1;
    g->lastPuPulse    = -1;
    g->lastBoostAnim  = -1;
    g->puKind = PU_NONE; g->puTimer = 0;

    snakes_reset(g, 1);
    s1->score = 0; s2->score = 0;
    boss_init(g);

    if (g->numPlayers == 2) {
        led_set(1);
        score_show(0, 0);
    } else {
        led_set(1);
        score_show(0, g->best > 99 ? 99 : g->best);
    }

    g->hudDirty = 0; g->sceneDirty = 1;
    initial_food(g);
}

/* --------------------------- input game --------------------------- */
static void set_dir(game_t *g, int si, int dx, int dy) {
    snake_t *sn = &g->sn[si];
    if (!sn->alive) return;
    if (dx == -sn->dirX && dy == -sn->dirY) return;
    sn->pdx = dx; sn->pdy = dy; sn->pend = 1;
}

static void to_menu(game_t *g) {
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
        if (up)   { g->menuRow = (g->menuRow == 0) ? (MENU_ROWS - 1) : (g->menuRow - 1); g->menuDirty = 1; }
        if (down) { g->menuRow = (g->menuRow + 1 >= MENU_ROWS) ? 0 : (g->menuRow + 1); g->menuDirty = 1; }
        if (go) {
            sfx(SFX_SELECT);
            if (g->menuRow == 0) { play_start(g); return; }
            if (g->menuRow == 1) { g->state = ST_SETUP; g->setupRow = 0; g->setupDirty = 1; return; }
            g->state = ST_GUIDE; g->guideDirty = 1; return;
        }
        return;
    }
    if (g->state == ST_SETUP) {
        int up   = key_pressed(KEY_UP)   || key_pressed(KEY_W);
        int down = key_pressed(KEY_DOWN) || key_pressed(KEY_S);
        int tog  = key_pressed(KEY_LEFT) || key_pressed(KEY_RIGHT) ||
                   key_pressed(KEY_A)    || key_pressed(KEY_D)     || key_pressed(KEY_SPACE);
        if (up)   { g->setupRow = (g->setupRow == 0) ? (SETUP_ROWS - 1) : (g->setupRow - 1); g->setupDirty = 1; }
        if (down) { g->setupRow = (g->setupRow + 1 >= SETUP_ROWS) ? 0 : (g->setupRow + 1); g->setupDirty = 1; }
        if (tog) {
            sfx(SFX_SELECT);
            if (g->setupRow == 0) { g->optMode = !g->optMode; g->setupDirty = 1; }
            if (g->setupRow == 1) { g->optSpeed = (g->optSpeed + 1 >= 5) ? 0 : (g->optSpeed + 1); g->setupDirty = 1; }
            if (g->setupRow == 2) { g->optMap = (g->optMap + 1) & 3; g->setupDirty = 1; }
            if (g->setupRow == 3) { g->optTheme = (g->optTheme + 1) & 3; g->theme = g->optTheme; g->setupDirty = 1; }
            if (g->setupRow == 4) { g->optWrap = !g->optWrap; g->setupDirty = 1; }
            if (g->setupRow == 5) { g->optEndless = !g->optEndless; g->setupDirty = 1; }
            if (g->setupRow == 6) { g->optSkin1 = (g->optSkin1 + 1 >= 6) ? 0 : (g->optSkin1 + 1); g->setupDirty = 1; }
            if (g->setupRow == 7) { g->optSkin2 = (g->optSkin2 + 1 >= 6) ? 0 : (g->optSkin2 + 1); g->setupDirty = 1; }
        }
        if (key_pressed(KEY_ENTER)) { sfx(SFX_SELECT); play_start(g); return; }
        if (key_pressed(KEY_ESC) || key_pressed(KEY_P)) {
            g->state = ST_MENU; g->menuDirty = 1;
        }
        return;
    }
    if (g->state == ST_GUIDE) {
        if (key_pressed(KEY_ENTER) || key_pressed(KEY_ESC) || key_pressed(KEY_P) ||
            key_pressed(KEY_SPACE)) {
            sfx(SFX_SELECT);
            g->state = ST_MENU; g->menuDirty = 1;
        }
        return;
    }
    if (g->state == ST_PLAY) {
        if (key_pressed(KEY_ESC)) { g->bannerT = 0; to_menu(g); return; }
        if (key_pressed(KEY_P))   { g->state = ST_PAUSE; g->pauseDirty = 1; return; }

        /* Selama countdown transisi stage, tahan input gerak/boost agar tidak salah belok */
        if (g->bannerT > 0) return;

        /* OVERDRIVE BOOST: tekan SPACE saat 3 sel energi penuh */
        if (key_pressed(KEY_SPACE) && g->boostCharge >= 3 && g->boostT == 0 && g->sn[0].alive) {
            int hi = (g->sn[0].head - 1) & SNAKE_MASK;
            int hx = g->sn[0].body[hi].x, hy = g->sn[0].body[hi].y;
            g->boostCharge = 0;
            g->boostT = T_BOOST;      /* 3.2 detik Overdrive (192 frame) */
            g->lastBoostAnim = -1;
            g->hudDirty = 1;
            sfx(SFX_POWER);

            if (g->bossFight && g->boss.active) {
                g->boss.frightT = 240; /* Pac-Man jadi biru, lambat & kena 2x DMG! */
                if (g->hantuT < 90) g->hantuT = 90; /* shield 1.5 detik */
                redraw_snakes_only(g);
                spawn_projectile(g, hx - 1, hy - 1, -1, -1, 1);
                spawn_projectile(g, hx + 1, hy - 1,  1, -1, 1);
                boss_draw(g);
            } else {
                if (g->hantuT < 120) g->hantuT = 120; /* Turbo + Ghost clutch */
                redraw_snakes_only(g);
            }
        }

        if (g->optMode != GM_2P) {
            if (key_pressed(KEY_UP)    || key_pressed(KEY_W)) set_dir(g, 0,  0, -1);
            if (key_pressed(KEY_DOWN)  || key_pressed(KEY_S)) set_dir(g, 0,  0,  1);
            if (key_pressed(KEY_LEFT)  || key_pressed(KEY_A)) set_dir(g, 0, -1,  0);
            if (key_pressed(KEY_RIGHT) || key_pressed(KEY_D)) set_dir(g, 0,  1,  0);
        } else {
            if (key_pressed(KEY_W)) set_dir(g, 0,  0, -1);
            if (key_pressed(KEY_S)) set_dir(g, 0,  0,  1);
            if (key_pressed(KEY_A)) set_dir(g, 0, -1,  0);
            if (key_pressed(KEY_D)) set_dir(g, 0,  1,  0);
            if (key_pressed(KEY_UP)    ) set_dir(g, 1,  0, -1);
            if (key_pressed(KEY_DOWN)  ) set_dir(g, 1,  0,  1);
            if (key_pressed(KEY_LEFT)  ) set_dir(g, 1, -1,  0);
            if (key_pressed(KEY_RIGHT) ) set_dir(g, 1,  1,  0);
        }
        return;
    }
    if (g->state == ST_PAUSE) {
        if (key_pressed(KEY_ESC)) { to_menu(g); return; }
        if (key_pressed(KEY_P) || key_pressed(KEY_ENTER) || key_pressed(KEY_SPACE)) {
            g->state = ST_PLAY;
            g->sceneDirty = 1;
            g->bannerDrawn = 0;
            g->lastBannerSec = -1;
            g->lastBannerBarW = -1;
        }
        return;
    }
    if (g->state == ST_GAMEOVER || g->state == ST_WIN) {
        int up   = key_pressed(KEY_UP)   || key_pressed(KEY_W);
        int down = key_pressed(KEY_DOWN) || key_pressed(KEY_S);
        int go   = key_pressed(KEY_ENTER)|| key_pressed(KEY_SPACE);
        if (up || down) { g->endRow = !g->endRow; g->endDirty = 1; }
        if (go) {
            sfx(SFX_SELECT);
            if (g->endRow == 0) { play_start(g); return; }
            to_menu(g);
            return;
        }
        if (key_pressed(KEY_ESC)) to_menu(g);
    }
}

/* --------------------------- update game -------------------------- */
static void game_update(game_t *g) {
    int stepDelay;
    if (g->state != ST_PLAY) return;

    /* Bekukan seluruh pergerakan ular & timer selama banner transisi stage tampil */
    if (g->bannerT > 0) {
        g->bannerT--;
        if (g->bannerT == 0) {
            g->bannerDrawn = 0;
            g->lastBannerSec = -1;
            g->lastBannerBarW = -1;
            g->moveTick = 0;
            g->sceneDirty = 1;
        }
        return;
    }

    if (g->gandaT > 0)  { g->gandaT--;  if (g->gandaT == 0)  g->hudDirty = 1; }
    if (g->hantuT > 0)  {
        g->hantuT--;
        if (g->hantuT == 0) {
            g->hudDirty = 1;
            redraw_snakes_only(g);
        }
    }
    if (g->lambatT > 0) { g->lambatT--; if (g->lambatT == 0) g->hudDirty = 1; }
    if (g->boostT > 0)  {
        g->boostT--;
        if (g->boostT == 0) {
            g->hudDirty = 1;
            redraw_snakes_only(g);
        } else if ((g->boostT & 3) == 0) {
            redraw_snakes_only(g);
        }
    }
    if (g->invulnT > 0) {
        g->invulnT--;
        if (g->invulnT == 0 || ((g->invulnT & 3) == 0)) {
            redraw_snakes_only(g);
        }
    }

    if (g->puTimer > 0) {
        g->puTimer--;
        if (g->puTimer == 0 && g->puKind != PU_NONE) {
            if (!on_snake(g, g->puCell.x, g->puCell.y) &&
                !boss_hit_cell(g, g->puCell.x, g->puCell.y)) {
                restore_cell(g, g->puCell.x, g->puCell.y);
            }
            g->puKind = PU_NONE;
            g->lastPuPulse = -1;
        }
    }

    if (g->bossFight) {
        boss_update(g);
        if (g->state != ST_PLAY) return;
    }

    stepDelay = g->moveEvery;
    if (g->lambatT > 0 && !g->bossFight) stepDelay += 3;
    if (g->boostT > 0 && stepDelay > 2) stepDelay--;

    g->moveTick++;
    if (g->moveTick >= stepDelay) {
        g->moveTick = 0;
        if (g->sn[0].alive) snake_step(g, 0);
        if (g->state == ST_PLAY && g->numPlayers == 2 && g->sn[1].alive) {
            snake_step(g, 1);
        }
    }
}

/* ---------------------------- draw game --------------------------- */
static void banner_stage_draw(game_t *g) {
    const theme_t *t = TH();
    unsigned char sc = SKIN[g->speedLvl].head;
    int sec = ((g->bannerT - 1) >> 5) + 1; /* 3, 2, 1 tanpa operasi pembagian! */
    int barW = g->bannerT >> 1;            /* 48..0 piksel */

    /* Gambar kotak banner di y=22..56 (jauh di atas posisi ular di py=72) */
    if (!g->bannerDrawn) {
        g->bannerDrawn = 1;
        fb_rect(32, 22, 96, 35, t->bg);
        fb_frame(32, 22, 96, 35, sc);
        fb_frame(34, 24, 92, 31, t->accent);
        text_center(27, TAHAP_TEKS[g->stage - 1], sc, 2);
        fb_frame(55, 49, 50, 5, t->gray);
        if (barW > 0) fb_rect(56, 50, barW, 3, t->accent);
        g->lastBannerBarW = barW;
    }

    if (sec != g->lastBannerSec) {
        const char *rtxt = (sec >= 3) ? "GET READY: 3" :
                           (sec == 2  ? "GET READY: 2" : "GET READY: 1");
        g->lastBannerSec = sec;
        fb_rect(40, 41, 80, 6, t->bg);
        text_center(41, rtxt, t->text, 1);
    }

    if (barW != g->lastBannerBarW) {
        if (barW < g->lastBannerBarW) {
            fb_rect(56 + barW, 50, g->lastBannerBarW - barW, 3, t->bg);
        } else if (barW > 0) {
            fb_rect(56, 50, barW, 3, t->accent);
        }
        g->lastBannerBarW = barW;
    }
}

static void game_draw(game_t *g) {
    unsigned int fc = frame_count();

    if (g->state == ST_MENU) {
        if (g->menuDirty) { menu_screen_draw(g); g->menuDirty = 0; }
        if ((fc & 3) == 0) menu_attract_step(g);
        if (fc & 32)
            text_center(106, "ENTER:SELECT   UP/DN:MOVE", TH()->gray, 1);
        else
            fb_rect(12, 106, 136, 6, TH()->bg);
        return;
    }
    if (g->state == ST_SETUP) {
        if (g->setupDirty) { setup_screen_draw(g); g->setupDirty = 0; }
        if (fc & 32)
            text_center(107, "< > CHANGE   ENTER:PLAY", TH()->gray, 1);
        else
            fb_rect(12, 107, 136, 6, TH()->bg);
        return;
    }
    if (g->state == ST_GUIDE) {
        if (g->guideDirty) { guide_screen_draw(g); g->guideDirty = 0; }
        return;
    }
    if (g->state == ST_PLAY) {
        if (g->sceneDirty) {
            scene_screen_draw(g);
            g->sceneDirty = 0;
            g->hudDirty = 0;
            g->lastFruitPulse = -1;
            g->lastPuPulse = -1;
            g->lastBoostAnim = -1;
            g->bannerDrawn = 0;
            g->lastBannerSec = -1;
            g->lastBannerBarW = -1;
        }
        if (g->hudDirty) { hud_draw(g); g->hudDirty = 0; }

        /* Animasi kapsul booster di HUD saat READY (glow) atau ACTIVE (draining bar) */
        if (g->boostT > 0 || g->boostCharge >= 3) {
            int animKey = (g->boostT > 0)
                ? (((g->boostT + 15) >> 4) << 2) | ((fc >> 2) & 3)
                : ((fc >> 3) & 3);
            if (animKey != g->lastBoostAnim) {
                g->lastBoostAnim = animKey;
                hud_draw_boost(g, 97, animKey & 3);
            }
        }

        /* Selama countdown transisi stage, tampilkan banner & biarkan ular diam jelas terlihat */
        if (g->bannerT > 0) {
            banner_stage_draw(g);
            return;
        }


        {
            int fp = (fc >> 3) & 1;
            if (fp != g->lastFruitPulse) {
                g->lastFruitPulse = fp;
                draw_fruit_cell(g, g->food.x, g->food.y, fp);
            }
        }
        if (g->puKind != PU_NONE && g->puTimer > 0) {
            int pp = (fc >> 3) & 1;
            if (pp != g->lastPuPulse) {
                g->lastPuPulse = pp;
                draw_powerup_cell(g, g->puCell.x, g->puCell.y, pp);
            }
        }
        return;
    }
    if (g->state == ST_PAUSE) {
        if (g->pauseDirty) { pause_screen_draw(); g->pauseDirty = 0; }
        if (fc & 32) text_center(43, "PAUSED", TH()->text, 2);
        else         fb_rect(42, 43, 76, 12, TH()->bg);
        return;
    }
    if (g->endDirty) { end_screen_draw(g); g->endDirty = 0; }
}

/* ------------------------------- main ----------------------------- */
static void game_init(game_t *g) {
    int i;
    g->state = ST_MENU; g->best = 0;
    g->menuRow = 0; g->setupRow = 0; g->endRow = 0;
    g->optMode = GM_ARCADE;
    g->optSpeed = SPD_AUTO;
    g->opt2P = 0; g->optEndless = 0; g->optMap = 2; g->optTheme = 0; g->optWrap = 0;
    g->optSkin1 = 0; g->optSkin2 = 1;
    g->theme = 0; g->map = 2; g->numPlayers = 1; g->winner = -1;
    g->puKind = PU_NONE; g->puTimer = 0;
    g->gandaT = g->hantuT = g->lambatT = 0;
    g->boostCharge = 0; g->boostT = 0;
    g->bossLives = BOSS_LIVES; g->invulnT = 0; g->bossFight = 0;
    g->lastFruitPulse = -1; g->lastPuPulse = -1; g->lastBoostAnim = -1;
    g->bannerDrawn = 0; g->lastBannerSec = -1; g->lastBannerBarW = -1;
    g->boss.active = 0;
    g->boss.frightT = 0;
    g->boss.lastWarnOn = -1;
    g->demoIdx = 0;
        for (i = 0; i < MAX_PROJ; i++) g->proj[i].active = 0;
    g->menuDirty = 1; g->setupDirty = 0; g->guideDirty = 0;
    g->hudDirty = 0; g->pauseDirty = 0; g->endDirty = 0; g->sceneDirty = 0;
    led_set(0);
    score_show(0, 0);
}

int main(void) {
    hal_init();
    game_init(&G);

    for (;;) {
        wait_vsync();
        game_input(&G);
        game_update(&G);
        game_draw(&G);
    }
}