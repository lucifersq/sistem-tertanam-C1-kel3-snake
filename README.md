<div align="center">

# 🐍 Snake Deluxe

### Game 2D pada Prosesor RISC-V (RV32I) di FPGA Basys 3

![RISC-V](https://img.shields.io/badge/ISA-RISC--V%20RV32I-283272?style=for-the-badge)
![FPGA](https://img.shields.io/badge/FPGA-Basys%203%20(Artix--7)-0A7E8C?style=for-the-badge)
![Vivado](https://img.shields.io/badge/Vivado-2026.1-D9534F?style=for-the-badge)
![Clock](https://img.shields.io/badge/Clock-25%20MHz-6C757D?style=for-the-badge)
![Tampilan](https://img.shields.io/badge/VGA-640%C3%97480%20%4060%20Hz-2E8B57?style=for-the-badge)

**Proyek Akhir Mata Kuliah Sistem Tertanam**
Program Studi Sarjana Terapan Teknik Elektronika · Fakultas Vokasi · Universitas Negeri Yogyakarta
Semester Gasal 2026/2027

**Kelas C1 · Kelompok 03**

[🎬 Video Demo](https://youtu.be/uNvQxQtfWm0) · [📊 Laporan Timing](release/timing_summary.txt) · [📈 Utilisasi FPGA](release/utilization.txt)

<br>

<img src="docs/snake_menu1.png?v=2" width="30%" alt="Menu utama">&nbsp;
<img src="docs/snake_play.png?v=2" width="30%" alt="Bermain">&nbsp;
<img src="docs/snake_gameover.png?v=2" width="30%" alt="Game over">

</div>

---

## 👥 Anggota Kelompok

| No | Nama | NIM | Peran |
|:--:|---|:--:|---|
| 1 | Restu Aji Dwi Nurcahya | 25090620011 | Integrasi game, build di Vivado dan pembuatan bitstream, pengelolaan repositori GitHub |
| 2 | Fatih Paruda Pradayan | 25090620010 | Pengujian di board Basys 3 (VGA, keyboard, 7-segment) dan perekaman video demo |
| 3 | Widya Kaila Putri | 25090620004 | Mengambil tangkapan layar dan foto kegiatan, mengisi tabel hasil pengamatan Langsung, melengkapi README, serta menyusun laporan |
| 4 | Ahmad Zaki Mu'alim | 25090620003 | Penyusunan laporan, editing video |
| 5 | Anggit Vino Alfathir | 25090620015 | Pengujian fitur game (mode, peta, tema, 2 pemain) |

## 📸 Tampilan

<div align="center">

| Menu utama | Pengaturan |
|:--:|:--:|
| <img src="docs/snake_menu1.png?v=2" width="360" alt="Menu utama"> | <img src="docs/snake_settings.png?v=2" width="360" alt="Settings"> |

| Bermain | Game over |
|:--:|:--:|
| <img src="docs/snake_play.png?v=2" width="360" alt="Bermain"> | <img src="docs/snake_gameover.png?v=2" width="360" alt="Game over"> |

| Power-up (2X / GHOST / SLOW) | Mode 2 pemain |
|:--:|:--:|
| <img src="docs/snake_powerup.png?v=2" width="360" alt="Power-up"> | <img src="docs/snake_2p.png?v=2" width="360" alt="2 pemain"> |

| Tema dan peta lain | Jeda |
|:--:|:--:|
| <img src="docs/snake_theme.png?v=2" width="360" alt="Tema"> | <img src="docs/snake_pause.png?v=2" width="360" alt="Jeda"> |

| Panduan (GUIDE) | Final boss (stage 5) |
|:--:|:--:|
| <img src="docs/snake_guide.png?v=2" width="360" alt="Panduan"> | <img src="docs/snake_boss.png?v=2" width="360" alt="Final boss"> |

</div>

## ✨ Fitur

<table>
<tr>
<td width="50%" valign="top">

### Fitur wajib
- 🎮 Kontrol 4 arah dengan **panah** atau **WASD**
- ⏱️ Gerak sinkron **60 FPS** lewat `wait_vsync()`
- 🍎 Makanan acak (`rand16()`), tidak pernah di atas badan atau rintangan
- 📏 Ular memanjang saat makan; mati bila menabrak dinding, rintangan, atau badan sendiri
- 🔢 Skor di layar **VGA** dan **7-segment**
- 🔁 Game over / menang, main lagi tanpa reset board

</td>
<td width="50%" valign="top">

### Pengembangan dan bonus
- 🧭 Menu utama **PLAY / SETTINGS / GUIDE**, layar pengaturan, layar panduan
- 🏁 Mode **STAGE** (stage 1–4, lalu **stage 5 = FINAL BOSS** Mega Pac-Man 3 fase, 3 nyawa) dan **ENDLESS** (selesai di skor 99)
- 👥 **1 atau 2 pemain** di satu keyboard (P1 = `WASD`, P2 = panah / tombol board)
- ⚡ **Overdrive**: makan 3 buah, tekan `Spasi` (efek neon, tembakan ke boss)
- 🎚️ Kecepatan: **AUTO** (naik per level) atau SLOW / NORMAL / FAST / TURBO
- 🗺️ 4 peta · 🎨 4 tema (CYBER, CLASSIC, SAKURA, SOLAR) · 🧱 dinding solid atau tembus
- 🌈 6 skin ular, kepala dan ekor bergaya pixel-art
- 🍇 4 jenis buah (1 / 2 / 3 / 4 poin, dua kali lipat saat GANDA; skor tampil apa adanya di 7-segment)
- 💎 Power-up **2X** skor ganda · **GHOST** hantu · **SLOW** lambat
- ⏸️ Pause/resume, skor tertinggi (BEST), LED = level, nyawa, dan HP boss

</td>
</tr>
</table>

## 🎹 Kontrol

| Layar | Tombol |
|---|---|
| **Menu** | `W/S` atau `↑/↓` pilih (PLAY / SETTINGS / GUIDE) · `Enter`/`Spasi` konfirmasi |
| **Settings** | `W/S` atau `↑/↓` pilih baris · `A/D`, `←/→` atau `Spasi` ubah nilai · `Enter` mulai · `Esc`/`P` kembali |
| **Bermain (1P)** | `↑↓←→` atau `WASD` arah · `Spasi` Overdrive (bila 3 energi penuh) · `P` jeda · `Esc` menu |
| **Bermain (2P)** | P1 = `W A S D` · P2 = `↑ ↓ ← →` atau tombol board btnU/D/L/R · `P` jeda |
| **GUIDE** | `Enter`/`Esc` kembali |
| **Jeda** | `P`/`Enter`/`Spasi` lanjut · `Esc` menu |
| **Game over / menang** | `↑/↓` pilih PLAY AGAIN atau MAIN MENU · `Enter` konfirmasi |
| **Board Basys 3** | `btnU/D/L/R` = panah · `btnC` = Enter/Spasi · **`SW15` atas = reset, bawah = jalan** |

<details>
<summary><b>Alur layar game (state machine)</b></summary>

```mermaid
stateDiagram-v2
    [*] --> MENU
    MENU --> SETUP: SETTINGS
    SETUP --> MENU: Esc / P
    SETUP --> PLAY: Enter
    MENU --> PLAY: PLAY
    MENU --> GUIDE: GUIDE
    GUIDE --> MENU: Enter / Esc
    PLAY --> PAUSE: P
    PAUSE --> PLAY: P / Enter
    PAUSE --> MENU: Esc
    PLAY --> GAMEOVER: tabrakan
    PLAY --> WIN: boss kalah / skor 99 (ENDLESS)
    GAMEOVER --> PLAY: PLAY AGAIN
    GAMEOVER --> MENU: MAIN MENU
    WIN --> PLAY: PLAY AGAIN
    WIN --> MENU: MAIN MENU
```

</details>

## 🛠️ Cara Build

Perintah dijalankan dari terminal **MSYS2 UCRT64** (Windows) di folder kit.

**1. Uji cepat di laptop** (SDL2; `F12` = screenshot)
```bash
make pc APP=game
```

**2. Compile untuk RISC-V**
```bash
make rv APP=game CROSS=riscv-none-elf- MARCH=rv32i
```

**3. Bitstream di Vivado 2026.1** (Window → Tcl Console, gunakan `/`)
```tcl
cd D:/rv32-game-kit/rv32-game-kit
source hw/vivado/create_project.tcl
source hw/vivado/build_bitstream.tcl
```

**4. Program board:** Hardware Manager → Auto Connect → Program Device → `release/rv32_game.bit`, lalu turunkan **SW15**.

> Makefile memakai `-Os` (optimasi ukuran) supaya program muat dalam batas **28 KB** (program + data; 4 KB sisanya untuk stack, dijaga oleh `link.ld`).
>
> Simulasi SoC dengan GHDL (opsional): `make sim APP=game FRAMES=3`

## 🧠 Arsitektur SoC

```mermaid
flowchart LR
    CPU["Inti RV32I<br/>multi-cycle, 25 MHz"] <--> BUS{{"Bus MMIO"}}
    BUS <--> MEM["Memori utama<br/>32 KB (8 RAMB36)"]
    BUS <--> FB["Framebuffer 160×120<br/>RGB332 (8 RAMB36)"]
    FB --> VGA["VGA 640×480 @ 60 Hz"]
    KB["Keyboard USB<br/>(PS/2 lewat PIC24)"] --> BUS
    BUS --> SEG["7-segment · LED"]
    BUS <--> TIM["⏲️ Timer siklus 32 bit<br/>0x2000_0020"]
    BUS <--> MISC["FRAME · RAND · BTN · SW"]
```

## ⏲️ Tugas Hardware: Periferal Timer Siklus

Penghitung siklus clock **32 bit** yang dapat dibaca CPU, dipakai mengukur waktu eksekusi game. Naik 1 per siklus (25 MHz → 1 hitungan = 40 ns). Membaca alamat `0x2000_0020` memberi nilai hitungan; menulis apa saja menolkannya.

| Berkas | Fungsi |
|---|---|
| `hw/periph/cycle_timer.vhd` | Penghitung 32 bit |
| `hw/top/soc.vhd` | Dekoder MMIO baca/tulis di `0x2000_0020` |
| `hw/sim/tb_timer.vhd` | Testbench unit (`make simtimer`): reset, hitung, nolkan, luapan, 25.000 siklus = 1 ms |
| `sw/common/hal.h` · `sw/hal_rv.c` · `sw/hal_pc.c` | `cycle_count()` dan `cycle_reset()` |
| `sw/timer_test/` | Uji di inti RISC-V: loop ALU 4 siklus/iterasi, loop load 7 siklus/iterasi, reset, 1 frame VGA = 420.000 siklus |
| `sw/game_profile/` | Mengukur siklus `game_input`, `game_update`, `game_draw` pada game yang berjalan |

### Hasil pengukuran

Kolom Board diukur langsung di Basys 3: `timer_test.bit` untuk tiga baris pertama dan `game_profile.bit` untuk baris profil game (skenario otomatis: mode ENDLESS, tembus dinding, peta kosong). Kolom simulasi/emulator berasal dari GHDL dan dari emulator RV32I dengan model siklus yang sama seperti inti kit (ALU/branch/store 2 siklus, load 3 siklus).

| Pengukuran | Harapan | Simulasi / emulator | Board |
|---|--:|--:|--:|
| Loop ALU, 200 iterasi | 800 | **800** ✅ | **800** ✅ |
| Loop load, 200 iterasi | 1.400 | **1.400** ✅ | **1.400** ✅ |
| Satu frame VGA | 420.000 | **419.998** ✅ | **420.003** ✅ |
| `game_input` (maks) | | ±460 | 408 |
| `game_update` (maks, frame ular melangkah) | | ±10.300 | 8.463 (rata-rata 3.276) |
| `game_draw` (maks) | | ±165.000 | 143.284 |
| **Satu frame total (maks)** | ≤ 420.000 | ±171.000 | **147.585 (35%)** |
| Gambar arena (sekali, saat mulai) | | | 55.695 |

> Selama bermain satu frame maksimum memakai **147.585 siklus (35%)** dari anggaran 420.000, jadi 60 FPS terjaga. Skenario `game_profile` tidak memuat boss dan Overdrive; emulator memperkirakan frame terberat pada skenario itu sekitar 180.000 siklus (±43%), masih di bawah anggaran.

## 📊 Sumber Daya FPGA

Dari `release/utilization.txt` dan `release/timing_summary.txt` (xc7a35tcpg236-1):

| Sumber daya | Terpakai | Tersedia | Persentase |
|---|--:|--:|--:|
| Slice LUT | 1.713 | 20.800 | 8,24% |
| Slice Register (FF) | 650 | 41.600 | 1,56% |
| Block RAM Tile | 16 | 50 | 32,00% |
| DSP | 0 | 90 | 0% |
| **WNS** | **+21,364 ns** | | timing terpenuhi di 25 MHz |

Timer menambah hanya **+14 LUT dan +32 FF** (sebesar lebar penghitung). Block RAM: memori utama 8 RAMB36, framebuffer 8 RAMB36. Program game: 26.020 byte dari batas 28 KB.

## 📁 Struktur Repositori

```
hw/          VHDL: inti RV32I, memori, periferal, SoC, testbench, skrip Vivado
sw/game/     game.c (Snake Deluxe: Overdrive Edition)
sw/common/   HAL, font, gfx, libmini
sw/timer_test/   uji periferal timer
sw/game_profile/ profil siklus game
release/     rv32_game.bit, utilization.txt, timing_summary.txt (+ bitstream uji)
docs/        screenshot game
```

## 🤖 Pengungkapan Penggunaan AI dan Sumber

- Kode awal: **RV32 Game Kit** dari dosen pengampu (Faris Yusuf Baktiar, M.Cs.).
- Kelompok memakai tiga alat bantu AI:

| Alat bantu AI | Dipakai untuk |
|---|---|
| **GLM (Z.ai, GLM 3.5 Flash Max)** | Membuat kerangka dan versi awal game Snake Deluxe (`sw/game/game.c`): menu, settings, peta, tema, skin, power-up, mode 1P/2P, mode STAGE |
| **Claude Sonnet 5.5 (Anthropic), tingkat Medium** | Memandu langkah kerja proyek (instalasi tools, repositori, Vivado, bitstream); mereview dan menguji `game.c` dengan uji otomatis; memperbaiki bug (belok cepat dua kali yang menyebabkan mati, teks kedip yang tidak hilang, tata letak layar, celah di tembok, ular tetap berjalan saat banner stage); menambah mode ENDLESS, pengaturan kecepatan, dan kontrol 2 pemain di satu keyboard; menyesuaikan versi Gemini ke batas memori 28 KB (menghapus mode VS CPU dan mode Boss Rush terpisah, memindahkan boss menjadi stage 5, memangkas animasi kosmetik, mengecilkan sprite dan kode gambar); merancang dan menguji periferal timer (`cycle_timer.vhd`, `tb_timer.vhd`, `timer_test`, `game_profile`); membuat emulator RV32I untuk mengestimasi beban frame; membantu menyusun README dan dokumentasi |
| **Gemini (Google), mode *neon high*** | Mengembangkan `game.c` lebih lanjut: layar GUIDE, sprite buah dan power-up pixel-art, kepala dan ekor ular bergaya baru, Overdrive Booster, FINAL BOSS (Mega Pac-Man), mode lawan komputer (kemudian dihapus), dan pilihan kecepatan |

- Seluruh keluaran AI dijalankan dan diuji oleh kelompok (di laptop dan di board) sebelum dipakai.
- Tidak ada kode yang disalin dari kelompok lain.

## 🤝 Kontributor

<div align="center">

<a href="https://github.com/lucifersq/sistem-tertanam-C1-kel3-snake/graphs/contributors">
  <img src="https://contrib.rocks/image?repo=lucifersq/sistem-tertanam-C1-kel3-snake" alt="Kontributor repositori" />
</a>

Daftar di atas diambil otomatis dari riwayat commit di branch `main`. Rincian per anggota ada di [grafik kontributor](https://github.com/lucifersq/sistem-tertanam-C1-kel3-snake/graphs/contributors).

</div>

---

<div align="center">

Dibuat untuk Mata Kuliah **Sistem Tertanam** · Prodi D4 Teknik Elektronika · FV UNY

</div>
