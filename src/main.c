/* uv32-fw: custom firmware 7.4 for the Baofeng UV-32. Loaded through the radio's update loader
 * at 0x08001000; the loader is not touched. Transmit exists from 0.2: only while the talk button
 * is held, only inside 144-148 MHz, 420-450 MHz and on GMRS channels and repeater inputs, at a fixed low power setting, 3 minutes at most.
 *
 * Hardware facts are in ../docs/HARDWARE.md (taken from the factory program; receive, screen and keys
 * confirmed on the radio). The FM broadcast part follows the factory routines 0x0800889C
 * (start-up) and 0x0800DA6C (tune) and is not yet confirmed on the radio.
 */
#include <stdint.h>

#ifndef WX_PAGER
#define WX_PAGER 0
#endif

#define R32(a) (*(volatile uint32_t *)(a))
#define R16(a) (*(volatile uint16_t *)(a))

#define GPIOA 0x48000000u
#define GPIOB 0x48000400u
#define GPIOC 0x48000800u
#define GPIOD 0x48000C00u
#define GPIOF 0x48001400u
#define MODER   0x00
#define OTYPER  0x04
#define OSPEEDR 0x08
#define PUPDR   0x0C
#define IDR     0x10
#define ODR     0x14
#define BSRR    0x18
#define BRR     0x28
#define RCC_AHBENR R32(0x40021014u)

#define SYST_CSR R32(0xE000E010u)
#define SYST_RVR R32(0xE000E014u)
#define SYST_CVR R32(0xE000E018u)
#define SCB_AIRCR R32(0xE000ED0Cu)

#define U_ISR R32(0x4001381Cu)
#define U_ICR R32(0x40013820u)
#define U_RDR R32(0x40013824u)
#define U_TDR R32(0x40013828u)

#define LCD_CS  (1u << 10)   /* PC10 */
#define LCD_DC  (1u << 11)   /* PC11 */
#define LCD_WR  (1u << 12)   /* PC12 */
#define LCD_RST (1u << 6)    /* PF6 */
#define LCD_BL  (1u << 4)    /* PA4 */
#define WIDTH  240u
#define HEIGHT 320u

/* ---- serial port, exactly as the loader left it ---------------------------------- */
static uint32_t hist_hi, hist_lo;

static void restart(void)
{
    SCB_AIRCR = 0x05FA0004u;
    for (;;)
        ;
}

/* Watch for the loader's "enter update mode" frame: AA 42 00 00 00 83 F4 EF. */
static uint32_t lk_ff;
static void poll(void)
{
    if (R32(0x40013800u) & 0x20u)                  /* Bluetooth: its interrupt takes the bytes */
        return;
    uint32_t s = U_ISR;
    if (s & 0x0Fu)
        U_ICR = 0x0Fu;
    if (s & 0x20u) {
        uint32_t b = U_RDR & 0xFFu;
        hist_hi = (hist_hi << 8) | (hist_lo >> 24);
        hist_lo = (hist_lo << 8) | b;
        lk_ff = b == 0xFFu ? lk_ff + 1u : 0;        /* 8.5: a run of FF bytes is wavexradio.com knocking */
        if (hist_hi == 0xAA420000u && hist_lo == 0x0083F4EFu)
            restart();
    }
}

static volatile uint32_t u1q_r, u1q_w, u1q_on;  /* Bluetooth: bytes go out by interrupt (the module's serial is slow) */
static volatile uint8_t u1q[256];
static void put(uint32_t c)
{
    if (u1q_on) {
        uint32_t pm;
        __asm__ volatile("mrs %0, primask" : "=r"(pm));
        while (u1q_w - u1q_r >= 255u)             /* full: wait, or send one ourselves if interrupts are off */
            if ((pm & 1u) && (U_ISR & 0x80u)) {
                U_TDR = u1q[u1q_r & 255u];
                u1q_r++;
            }
        u1q[u1q_w & 255u] = (uint8_t)c;
        u1q_w++;
        R32(0x40013800u) |= 0x80u;               /* the send interrupt */
        return;
    }
    while (!(U_ISR & 0x80u))
        ;
    U_TDR = c & 0xFFu;
}

static void puts_(const char *s)
{
    while (*s)
        put((uint8_t)*s++);
}

static void put_hex(uint32_t v, int digits)
{
    for (int i = (digits - 1) * 4; i >= 0; i -= 4)
        put("0123456789abcdef"[(v >> i) & 15u]);
}

static void eol(void)
{
    put('\r');
    put('\n');
}

static void say(const char *s)
{
    put('#');
    puts_(s);
    eol();
}

static void delay_ms(uint32_t ms)
{
    while (ms--) {
        while (!(SYST_CSR & 0x10000u))
            poll();
    }
}

/* ---- pins ---------------------------------------------------------------------------- */
static void make_output(uint32_t port, uint32_t pin)
{
    uint32_t sh = pin * 2u;
    R32(port + OTYPER) &= ~(1u << pin);
    R32(port + OSPEEDR) |= 3u << sh;
    R32(port + PUPDR) &= ~(3u << sh);
    R32(port + MODER) = (R32(port + MODER) & ~(3u << sh)) | (1u << sh);
}

static void make_input_pullup(uint32_t port, uint32_t pin)
{
    uint32_t sh = pin * 2u;
    R32(port + MODER) &= ~(3u << sh);
    R32(port + PUPDR) = (R32(port + PUPDR) & ~(3u << sh)) | (1u << sh);
}

static void pins_init(void)
{
    RCC_AHBENR |= (1u << 17) | (1u << 18) | (1u << 19) | (1u << 20) | (1u << 22);   /* ports A, B, C, D, F */
    (void)RCC_AHBENR;
    R32(GPIOA + BRR) = LCD_BL;
    R32(GPIOC + BSRR) = LCD_CS | LCD_DC | LCD_WR;
    R32(GPIOF + BSRR) = LCD_RST;
    for (uint32_t i = 8; i < 16; i++)
        make_output(GPIOB, i);
    make_output(GPIOC, 10);
    make_output(GPIOC, 11);
    make_output(GPIOC, 12);
    make_output(GPIOF, 6);
    make_output(GPIOA, 4);
    for (uint32_t i = 2; i < 6; i++)             /* keypad columns */
        make_input_pullup(GPIOB, i);
    make_input_pullup(GPIOF, 7);                 /* the two keys with their own pins */
    make_input_pullup(GPIOD, 2);
}

/* ---- screen bus: the same order of edges as the factory program ------------------- */
static inline void bus(uint32_t b)
{
    R16(GPIOB + ODR) = (uint16_t)((R16(GPIOB + ODR) & 0x00FFu) | (b << 8));
}

static void wr_byte(uint32_t b)
{
    R32(GPIOC + BRR) = LCD_WR;
    bus(b);
    __asm__ volatile("nop");
    R32(GPIOC + BSRR) = LCD_WR;
}

static void lcd_cmd(uint32_t c)
{
    R32(GPIOC + BRR) = LCD_CS;
    R32(GPIOC + BRR) = LCD_DC;
    wr_byte(c);
    R32(GPIOC + BSRR) = LCD_CS;
}

static void lcd_data(uint32_t d)
{
    R32(GPIOC + BRR) = LCD_CS;
    R32(GPIOC + BSRR) = LCD_DC;
    wr_byte(d);
    R32(GPIOC + BSRR) = LCD_CS;
}

static void lcd_data16(uint32_t d)
{
    lcd_data(d >> 8);
    lcd_data(d & 0xFFu);
}

static const uint8_t init_seq[] = {
    0xB2, 5, 0x05, 0x05, 0x00, 0x33, 0x33,
    0xB7, 1, 0x35,
    0xC0, 1, 0x2C,
    0xC2, 1, 0x01,
    0xC3, 1, 0x0F,
    0xC4, 1, 0x20,
    0xC6, 1, 0x11,
    0xD0, 2, 0xA4, 0xA1,
    0xE8, 1, 0x03,
    0xE9, 3, 0x09, 0x09, 0x08,
    0xBB, 1, 0x3F,
    0xE0, 14, 0xD0, 0x05, 0x09, 0x09, 0x08, 0x14, 0x28, 0x33, 0x3F, 0x07, 0x13, 0x14, 0x28, 0x30,
    0xE1, 14, 0xD0, 0x05, 0x09, 0x09, 0x08, 0x03, 0x24, 0x32, 0x32, 0x3B, 0x14, 0x13, 0x28, 0x2F,
    0x36, 1, 0xC0,
    0x3A, 1, 0x05,
    0x21, 0,
    0x29, 0
};

static void lcd_init(void)
{
    R32(GPIOF + BSRR) = LCD_RST;
    delay_ms(5);
    R32(GPIOF + BRR) = LCD_RST;
    delay_ms(15);
    R32(GPIOF + BSRR) = LCD_RST;
    delay_ms(150);
    lcd_cmd(0x11);
    delay_ms(150);
    for (uint32_t i = 0; i < sizeof init_seq;) {
        uint32_t n;
        lcd_cmd(init_seq[i++]);
        for (n = init_seq[i++]; n; n--)
            lcd_data(init_seq[i++]);
    }
}

static uint32_t cx(uint32_t c);
static void lcd_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    color = cx(color);
    if (!w || !h || x >= WIDTH || y >= HEIGHT)
        return;
    if (x + w > WIDTH)
        w = WIDTH - x;
    if (y + h > HEIGHT)
        h = HEIGHT - y;
    lcd_cmd(0x2A);
    lcd_data16(x);
    lcd_data16(x + w - 1);
    lcd_cmd(0x2B);
    lcd_data16(y);
    lcd_data16(y + h - 1);
    lcd_cmd(0x2C);
    R32(GPIOC + BRR) = LCD_CS;
    R32(GPIOC + BSRR) = LCD_DC;
    for (uint32_t n = w * h; n; n--) {
        wr_byte(color >> 8);
        wr_byte(color & 0xFFu);
    }
    R32(GPIOC + BSRR) = LCD_CS;
}

#include "fonts.h"

/* ---- keys ---------------------------------------------------------------------------- */
#define K_NONE  0xFFu
#define K_MULTI 0xFEu
#define K_SIDE0 0x20u                         /* PF7 */
#define K_SIDE1 0x21u                         /* PD2 */

static void settle(void)
{
    for (volatile uint32_t i = 0; i < 400u; i++)
        ;
}

/* The key held down: row * 4 + column for the matrix (row 0 = the two keys wired to ground,
   rows 1-4 = PB12-PB15; columns 0-3 = PB2-PB5), K_SIDE0/1 for the two single keys, K_MULTI if
   more than one is down, or K_NONE. Every row is looked at, so two keys are never mistaken
   for one. */
static uint32_t scan(void)
{
    uint32_t found = K_NONE, count = 0, ground;
    if (!(R16(GPIOF + IDR) & (1u << 7))) {
        found = K_SIDE0;
        count++;
    }
    if (!(R16(GPIOD + IDR) & (1u << 2))) {
        found = K_SIDE1;
        count++;
    }
    R32(GPIOB + BSRR) = 0xF000u;                 /* no row driven: only the keys wired to ground show */
    settle();
    ground = (~(uint32_t)R16(GPIOB + IDR) >> 2) & 0xFu;
    for (uint32_t c = 0; c < 4; c++)
        if ((ground >> c) & 1u) {
            found = c;
            count++;
        }
    for (uint32_t r = 1; r < 5; r++) {
        R32(GPIOB + BSRR) = 0xF000u;
        R32(GPIOB + BRR) = 0x0800u << r;         /* row 1 = PB12 ... row 4 = PB15 */
        settle();
        uint32_t v = (~(uint32_t)R16(GPIOB + IDR) >> 2) & 0xFu & ~ground;
        for (uint32_t c = 0; c < 4; c++)
            if ((v >> c) & 1u) {
                found = r * 4 + c;
                count++;
            }
    }
    R32(GPIOB + BSRR) = 0xF000u;                 /* leave the lines high, as the screen bus idles */
    return count > 1 ? K_MULTI : found;
}


/* ---- radio chip bus, same order of edges as the factory routines 0x0800F868 / 0x0800F3A0 ---- */
#define RF_SCK (1u << 13)
#define RF_SDA (1u << 14)
#define RF_SCN (1u << 15)
#define RX_A   (1u << 0)      /* PC0 */
#define TX_A   (1u << 1)      /* PC1: never driven high here */
#define TX_B   (1u << 2)      /* PC2: never driven high here */
#define RX_B   (1u << 3)      /* PC3 */
#define SPK    (1u << 4)      /* PC4 */
#define LAMP   (1u << 7)      /* PC7 */

static void rf_wait(void)
{
    for (volatile uint32_t i = 0; i < 30u; i++)
        ;
}

static void rf_byte(uint32_t b)
{
    for (uint32_t i = 0; i < 8; i++, b <<= 1) {
        R32(GPIOC + BRR) = RF_SCK;
        if (b & 0x80u)
            R32(GPIOC + BSRR) = RF_SDA;
        else
            R32(GPIOC + BRR) = RF_SDA;
        rf_wait();
        R32(GPIOC + BSRR) = RF_SCK;
        rf_wait();
    }
}

static void rf_end(void)
{
    R32(GPIOC + BSRR) = RF_SCN;
    rf_wait();
    R32(GPIOC + BRR) = RF_SCK | RF_SDA;
}

static void rf_write(uint32_t reg, uint32_t val)
{
    R32(GPIOC + BRR) = RF_SCN;
    rf_wait();
    rf_byte(reg);
    rf_byte(val >> 8);
    rf_byte(val);
    rf_end();
}

static uint32_t rf_read(uint32_t reg)
{
    uint32_t v = 0;
    R32(GPIOC + BRR) = RF_SCN;
    rf_wait();
    rf_byte(reg | 0x80u);
    R32(GPIOC + BRR) = RF_SCK;
    rf_wait();
    R32(GPIOC + MODER) &= ~(3u << 28);            /* data line becomes an input */
    for (uint32_t i = 0; i < 16; i++) {
        R32(GPIOC + BSRR) = RF_SCK;
        rf_wait();
        v = (v << 1) | ((R16(GPIOC + IDR) >> 14) & 1u);
        R32(GPIOC + BRR) = RF_SCK;
        rf_wait();
    }
    R32(GPIOC + MODER) |= 1u << 28;               /* and an output again, as the factory routine does */
    rf_end();
    return v;
}

/* What the factory start-up routine (0x0800DE00) writes, in its order. */
static const uint8_t rf_init_seq[] = {      /* register, value high, value low */
    0x00,0x80,0x00,0x00,0x00,0x00,0x37,0x9d,0x1f,0x10,0x03,0x18,0x11,0x03,0x3a,0x12,0x03,0xdb,0x13,0x03,0xde,0x14,0x02,0x10,0x49,0x2a,0x32,0x7b,0x73,0xdc,0x17,0x78,0x29,0x1c,0x04,0x22,0x1d,0x2a,0xab,0x1e,0x4c,0x58,0x1f,0x16,0x57,0x3e,0x94,0xc6,0x73,0x66,0x81,0x77,0x88,0xef,0x28,0x0b,0x40,0x29,0xaa,0x00,0x2a,0x66,0x00,0x2c,0x00,0x22,0x2f,0x98,0x90,0x53,0x20,0x28,0x7e,0x30,0x3e,0x19,0x10,0x41,0x3a,0x9a,0x7c,0x46,0x60,0x50,0x4d,0xa0,0x15,0x4e,0x5c,0x10,0x4f,0x2a,0x28,0x4c,0xe5,0x20,0x25,0x6d,0xba,0xff,0x00,0x00,0x7d,0xe9,0x12,0x48,0xb3,0xff,0x09,0x00,0x6f,0x09,0x10,0x6b,0x09,0x20,0x67,0x09,0x30,0x62,0x09,0x40,0x50,0x09,0x50,0x47,0x09,0x60,0x3a,0x09,0x70,0x2c,0x09,0x80,0x41,0x09,0x90,0x37,0x09,0xa0,0x25,0x09,0xb0,0x17,0x09,0xc0,0xe4,0x09,0xd0,0xcb,0x09,0xe0,0xb5,0x09,0xf0,0x9f,0x74,0xfe,0xf0,0x44,0x8d,0x8f,0x45,0x33,0x59
};


/* ---- small helpers ----------------------------------------------------------------------- */
/* The core has no divide instruction and there is no library: plain long division. */
static uint32_t __attribute__((noinline)) udiv(uint32_t n, uint32_t d, uint32_t *rem)
{
    uint32_t q = 0, r = 0;
    for (uint32_t i = 32; i--;) {
        r = (r << 1) | ((n >> i) & 1u);
        q <<= 1;
        if (r >= d) {
            r -= d;
            q |= 1u;
        }
    }
    *rem = r;
    return q;
}

/* ---- text -------------------------------------------------------------------------------- */
/* palette from the design: background 0B0F14, text F2F5F7, secondary A9B4BE, cyan 2DD4BF, blue 3B82F6,
   green 22C55E, yellow FACC15, red EF4444 */
#define C_BG    0x20u   /* 0x0000 black, as iOS dark mode */
#define C_BAR   0x21u   /* 0x0000 */
#define C_TILE  0x22u   /* 0x18E3 iOS-style card #1C1C1E */
#define C_TEXT  0x23u   /* 0xFFFF */
#define C_DIM   0x24u   /* 0x8C72 #8E8E93 */
#define C_FREQ  0x25u   /* 0xFE62 */
#define C_GREEN 0x26u   /* 0x368B #30D158 */
#define C_RED   0x27u   /* 0xF904 #FF453A */
#define C_CYAN  0x28u   /* 0x2EB7 */
#define C_BLUE  0x29u   /* 0x0C3F #0A84FF */
#define C_YEL   0x2Au   /* 0xFE62 */
#define C_SEG   0x2Bu   /* 0x39C7 #3A3A3C */
#define C_ORNG  0x2Cu   /* 0xFBE0 #FF9F0A */
#define C_PURP  0x2Du   /* 0xBADE #BF5AF2 */
#define C_GROUP 0x2Eu   /* 0x2965 #2C2C2E */
#define C_WALL  0x2Fu   /* 0x0885 wallpaper band */
#define C_SELR  0x30u   /* 0x4A69 selected settings row */
#define C_ACCENT 0x31u
/* 8.5: a colour is either one of these palette numbers (0x20 + n: as RGB565 that would be an all but black blue
   nobody draws with) or plain RGB565. The two places that put pixels on the screen (lcd_rect, text) look
   palette numbers up in pal[], so a theme can change every colour. */
#define PAL_N 18u
static uint16_t pal[PAL_N];
static const uint16_t pal0[PAL_N - 1u] = { 0x0000, 0x0000, 0x18E3, 0xFFFF, 0x8C72, 0xFE62, 0x368B, 0xF904, 0x2EB7, 0x0C3F, 0xFE62, 0x39C7, 0xFBE0, 0xBADE, 0x2965, 0x0885, 0x4A69 };
static uint32_t cx(uint32_t c)
{
    return (c >> 5) == 1u ? pal[c & 31u] : c;
}

/* The clicking knob: both lines flip on each click; the one that moves first gives the direction
   (PC9 first = clockwise). Looked at often, also while drawing, so quick turns are not lost. */
static uint32_t knob, knob_pending;
static int32_t knob_turned;

static void knob_poll(void)
{
    uint32_t now = (R16(GPIOC + IDR) >> 8) & 3u;
    if (now == knob)
        return;
    if (!knob_pending) {
        uint32_t diff = now ^ knob;
        knob_pending = diff == 2u ? 1 : diff == 1u ? 2 : 0;
    }
    knob = now;
    if ((now == 0u || now == 3u) && knob_pending) {
        knob_turned += knob_pending == 1 ? 1 : -1;
        knob_pending = 0;
    }
}

static uint32_t big_text;                         /* small text drawn in the medium size. 7.1: one font set (the
                                                     bold one); the light set went to make room (18 KB) */
#define F_BIG F0_BIG
#define F_MED F0_MED
#define F_SML (*(big_text ? &F0_MED : &F0_SML))
#define SML_W (big_text ? 11u : 8u)
#define F_S8 F0_SML                                /* always the small size: the card layout needs it */

static void lcd_window(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    lcd_cmd(0x2A);
    lcd_data16(x);
    lcd_data16(x + w - 1);
    lcd_cmd(0x2B);
    lcd_data16(y);
    lcd_data16(y + h - 1);
    lcd_cmd(0x2C);
    R32(GPIOC + BRR) = LCD_CS;
    R32(GPIOC + BSRR) = LCD_DC;
}

/* Whole screen to black, quickly: the data lines stay at zero and only the write line toggles. */
static void lcd_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color);
static void lcd_clear(void)                       /* the whole screen in the background colour */
{
    lcd_rect(0, 0, WIDTH, HEIGHT, C_BG);
}

/* one colour channel, a of 3 parts foreground */
static uint32_t mix(uint32_t f, uint32_t b, uint32_t a)
{
    return ((f * a + b * (3u - a)) * 171u) >> 9;
}

static void text(const Font *f, uint32_t x, uint32_t y, const char *s, uint32_t fg, uint32_t bg)
{
    uint32_t sh[4];
    fg = cx(fg);
    bg = cx(bg);
    for (uint32_t a = 0; a < 4; a++)
        sh[a] = (mix(fg >> 11, bg >> 11, a) << 11) | (mix((fg >> 5) & 63u, (bg >> 5) & 63u, a) << 5) | mix(fg & 31u, bg & 31u, a);
    for (; *s; s++, x += f->w) {
        uint32_t c = (uint8_t)*s - f->first, acc = 0, left = 0, blank = c >= f->count;   /* outside the font: blank */
        if (x + f->w > WIDTH)
            break;
        const uint8_t *p = f->bits + (blank ? 0 : c * f->stride);
        knob_poll();
        lcd_window(x, y, f->w, f->h);
        for (uint32_t n = (uint32_t)f->w * f->h; n; n--) {
            if (!left) {
                acc = blank ? 0 : *p++;
                left = 4;
            }
            uint32_t px = sh[(acc >> 6) & 3u];
            acc <<= 2;
            left--;
            wr_byte(px >> 8);
            wr_byte(px & 0xFFu);
        }
        R32(GPIOC + BSRR) = LCD_CS;
    }
}

/* Key hints and other fine print: left out when the large text size is chosen (no room). */
static void hint(uint32_t x, uint32_t y, const char *s)
{
    if (!big_text)
        text(&F_SML, x, y, s, C_DIM, C_BG);
}

static char ln[32];

static void ln_clear(uint32_t n)
{
    for (uint32_t i = 0; i < sizeof ln; i++)
        ln[i] = i < n ? ' ' : 0;
}

static void ln_str(uint32_t at, const char *s)
{
    while (*s && at < sizeof ln - 1)
        ln[at++] = *s++;
}

static void ln_num(uint32_t at, uint32_t v, uint32_t n, char pad)
{
    for (uint32_t i = n; i--;) {
        uint32_t r;
        v = udiv(v, 10, &r);
        ln[at + i] = (char)('0' + r);
        if (!v && i) {
            while (i--)
                ln[at + i] = pad;
            break;
        }
    }
}

/* ---- battery: converter channel 1 (PA1), register sequence as the factory routines 0x080130C8 and
   0x08009788 use it. Every wait has a limit, so a converter that never answers cannot hang the radio. */
#define ADC_ISR    R32(0x40012400u)
#define ADC_CR     R32(0x40012408u)
#define ADC_CFGR1  R32(0x4001240Cu)
#define ADC_SMPR   R32(0x40012414u)
#define ADC_CHSELR R32(0x40012428u)
#define ADC_DR     R32(0x40012440u)
static uint32_t batt, adc_ok;                     /* batt: 8-bit reading, 0 = none */

static uint32_t adc_wait(volatile uint32_t *reg, uint32_t mask, uint32_t set)
{
    for (uint32_t i = 0; i < 200000u; i++)
        if (((*reg & mask) != 0) == set)
            return 1;
    return 0;
}

static void batt_init(void)
{
    R32(0x40021018u) |= 1u << 9;                  /* converter clock on, then a reset pulse */
    R32(0x4002100Cu) |= 1u << 9;
    R32(0x4002100Cu) &= ~(1u << 9);
    R32(GPIOA + MODER) |= 3u << 2;                /* PA1 analogue */
    ADC_CFGR1 = 0;
    ADC_CHSELR = 2;
    ADC_SMPR = 7;
    ADC_CR = 0x80000000u;                         /* self-calibration */
    if (!adc_wait(&ADC_CR, 0x80000000u, 0))
        return;
    ADC_CR |= 1u;
    if (!adc_wait(&ADC_ISR, 1u, 1))
        return;
    adc_ok = 1;
}

/* One 8-bit conversion of the given channel mask (2 = PA1 battery, 1 = PA0), or 0x100 if it failed. */
static uint32_t adc_sample(uint32_t chsel)
{
    if (!adc_ok)
        return 0x100;
    ADC_CHSELR = 0;
    ADC_CHSELR = chsel;
    ADC_SMPR = 7;
    ADC_CR |= 4u;
    if (!adc_wait(&ADC_ISR, 4u, 1)) {
        adc_ok = 0;
        return 0x100;
    }
    ADC_ISR = 4u;
    return (ADC_DR >> 4) & 0xFFu;
}

static void batt_read(void)
{
    uint32_t v = adc_sample(2);
    batt = v < 0x100u ? v : 0;
}

/* A fully charged pack reads 174 on the test radio. Taking full as 8.4 V (two lithium cells), one count is
   8.4 / 174 V; the bar runs from 135 (about 6.5 V, empty) to 172. */
static uint32_t batt_bar(void)
{
    uint32_t v = batt > 135u ? batt - 135u : 0;
    v = (v * 20u * 886u) >> 15;                   /* x 20 / 37 */
    return v > 20u ? 20u : v;
}

__attribute__((unused)) static uint32_t batt_tenths(void)                 /* volts x 10 */
{
    return (batt * 84u * 377u) >> 16;             /* x 84 / 174 */
}

/* ---- FM broadcast chip: two-wire bus on PF4 (data) / PF5 (clock), device byte 0x60 ---------- */
#define FM_SDA (1u << 4)
#define FM_SCL (1u << 5)
#define FM_SEL (1u << 13)     /* PA13: the factory program takes it low for FM broadcast, high otherwise */

static void fm_wait(void)
{
    for (volatile uint32_t i = 0; i < 40u; i++)
        ;
}

static uint8_t fm_dev;   /* 8.2: FM chip address: 0 = 0x60 (most radios), 1 = 0x22 (the RDA5807M standard address, older batch) */
static uint8_t fm_nak;   /* the last address byte got no answer */
#define FM_DEV (fm_dev ? 0x22u : 0x60u)
static uint32_t fm_byte(uint32_t b)
{
    uint32_t nak;
    for (uint32_t i = 0; i < 8; i++, b <<= 1) {
        R32(GPIOF + ((b & 0x80u) ? BSRR : BRR)) = FM_SDA;
        fm_wait();
        R32(GPIOF + BSRR) = FM_SCL;
        fm_wait();
        R32(GPIOF + BRR) = FM_SCL;
        fm_wait();
    }
    R32(GPIOF + 0x0C) = (R32(GPIOF + 0x0C) & ~(3u << 8)) | (1u << 8);   /* pull-up: no chip = no answer */
    R32(GPIOF + MODER) &= ~(3u << 8);             /* let the chip answer */
    fm_wait();
    R32(GPIOF + BSRR) = FM_SCL;
    fm_wait();
    nak = (R32(GPIOF + IDR) >> 4) & 1u;
    R32(GPIOF + 0x0C) &= ~(3u << 8);
    R32(GPIOF + BRR) = FM_SCL;
    R32(GPIOF + BRR) = FM_SDA;
    R32(GPIOF + MODER) |= 1u << 8;
    fm_wait();
    return nak;
}

static void __attribute__((noinline)) fm_start(void)
{
    R32(GPIOF + BSRR) = FM_SDA;
    fm_wait();
    R32(GPIOF + BSRR) = FM_SCL;
    fm_wait();
    R32(GPIOF + BRR) = FM_SDA;                    /* start (also the repeated start of a read) */
    fm_wait();
    R32(GPIOF + BRR) = FM_SCL;
    fm_wait();
}
static void __attribute__((noinline)) fm_stop(void)
{
    R32(GPIOF + BRR) = FM_SDA;
    fm_wait();
    R32(GPIOF + BSRR) = FM_SCL;
    fm_wait();
    R32(GPIOF + BSRR) = FM_SDA;                   /* stop */
    fm_wait();
}
static void fm_write(uint32_t reg, uint32_t val)
{
    fm_start();
    fm_nak = (uint8_t)fm_byte(FM_DEV);
    fm_byte(reg);
    fm_byte(val >> 8);
    fm_byte(val);
    fm_stop();
}

static uint32_t fm_rbyte(uint32_t last)
{
    uint32_t v = 0;
    R32(GPIOF + MODER) &= ~(3u << 8);             /* data line: input */
    for (uint32_t i = 0; i < 8; i++) {
        fm_wait();
        R32(GPIOF + BSRR) = FM_SCL;
        fm_wait();
        v = (v << 1) | ((R32(GPIOF + IDR) >> 4) & 1u);
        R32(GPIOF + BRR) = FM_SCL;
    }
    R32(GPIOF + (last ? BSRR : BRR)) = FM_SDA;    /* acknowledge, or not after the last byte */
    R32(GPIOF + MODER) |= 1u << 8;
    fm_wait();
    R32(GPIOF + BSRR) = FM_SCL;
    fm_wait();
    R32(GPIOF + BRR) = FM_SCL;
    fm_wait();
    return v;
}

static uint32_t fm_read(uint32_t reg)
{
    uint32_t v;
    fm_start();
    fm_byte(FM_DEV);
    fm_byte(reg);
    fm_start();                                   /* repeated start */
    fm_byte(FM_DEV | 1u);
    v = fm_rbyte(0) << 8;
    v |= fm_rbyte(1);
    fm_stop();
    return v;
}

/* What the factory start-up routine (0x0800889C) writes after the reset and enable of register 2. */
static const uint16_t fm_init_seq[] = {
    0x05,0x00EF, 0x07,0x0202, 0x12,0x8660, 0x1B,0x8ADE, 0x36,0x7114, 0x39,0x1A16, 0x3B,0x273C,
    0x3C,0x3C41, 0x3D,0x0446, 0x3E,0x1E12, 0x3F,0x1428, 0x43,0x0202
};
#define FM_REG2 0xC061u

/* ---- state ---------------------------------------------------------------------------------- */
enum { M_CH, M_VFO, M_FM };
#include "chans.h"
/* The table is read through a pointer the compiler cannot see through, because the loader page may
   have replaced the list in the image. */
static inline const ChTab *chtab(void)
{
    const ChTab *p = &chtab_;
    __asm__ volatile("" : "+r"(p));
    return p;
}
/* 8.4: a list longer than the build holds lives in the memory chip at CHX_BASE: a 16-byte head ("CHXB",
   count, 8 spare) then the channels, 28 bytes each, as in the build's table. When the chip holds a list it
   replaces the build's one. The radio keeps, in the memory past its 4 KB of variables (free unless an update
   is running), a 16-bit key of each channel's frequency (for "which channel is this frequency") and four
   blocks of 16 channels read from the chip; CH(i) hands back channel i from the build or from a block. */
#define CHX_BASE 0x1F0000u
#define CHX_MAX 1000u
#define CHX_KEY ((volatile uint16_t *)0x20002000u)    /* 2000 bytes */
#define CHX_BLK ((Chan *)0x20002800u)                 /* 4 x 16 x 28 = 1792 bytes */
#define CHX_TAG ((volatile uint16_t *)0x20002F00u)    /* block held in each slot, plus one; [4] = next slot to reuse */
static uint16_t chx_n;
static const Chan *chp(uint32_t i);
static void chx_init(void);
static uint32_t xf_wake(void);
static void hw_release(void);
#define CH(i) (*chp(i))
/* Repeaters with their positions (7.2), for "the nearest repeaters": frequency and shift in 10 Hz, position
   in 1/10000 minute of arc (south and west negative), CTCSS tone number (0 = none), call sign. The build
   holds none: the flash page finds the table by its first word ("RPTB") and writes in the list the user
   picks there (a coordinator's CSV with latitude and longitude), like the channel list. */
typedef struct { uint32_t f; int32_t shift, lat, lon; uint8_t tone, flags; char name[6]; } Rptr;
/* 8.5: the list lives in the memory chip (RPX_BASE: "RPXB", count, then the records sorted by frequency),
   sent from wavexradio.com like the channel list. */
#define RPX_BASE 0x1B0000u
#define RPX_MAX 4000u
#define SAX_BASE 0x1A8000u                         /* satellites and passes ("SAXB") */
#define STU_BASE 0x1A6000u                         /* Studio: colours, sounds, texts, keys ("WXST") */
#define PIC_BASE 0x180000u                         /* the boot picture: 240 x 320, two bytes a dot, as the screen takes them */
#define XB ((uint8_t *)0x20003240u)                /* small buffers in the spare memory for records read from the chip */
static uint16_t rp_n, st_np;
static uint32_t st_txf, st_up;                      /* 8.5: following a satellite with an uplink: what the talk button sends on (Doppler corrected), and the nominal uplink */
static uint8_t st_tn;                               /* and its tone */
static uint8_t ch_mp;                               /* 8.5: the tuned channel's own power (bits 0-1: 1 low, 2 mid, 3 high) and receive mode (bits 2-4, as rxm) */
#define RXM (ch_mp >> 2 ? (uint32_t)(ch_mp >> 2) : rxm)
static uint32_t id_t0, id_last;
static uint8_t id_due;
static void zone_step(void);
static void side_act(uint32_t a);
static void cm_open(void);
static void cm_key(uint32_t k);
static uint32_t cp_due;
static uint8_t zone;                                /* 8.5: the chosen zone, 0 = every channel */
static uint8_t st_ns, stu_fl, stu_id, stu_nj, stu_nr, stu_nc, stu_key[4];
static void xf_read(uint32_t addr, uint8_t *to, uint32_t n);
static void *xr(uint32_t addr, uint32_t n, uint32_t slot)   /* n bytes of the chip at addr; buffer 0 to 3, 40 bytes each */
{
    uint8_t *b = XB + slot * 40u;
    uint32_t woke = xf_wake();
    xf_read(addr, b, n);
    if (woke)
        hw_release();
    return b;
}
#define RP_R(i) ((const Rptr *)xr(RPX_BASE + 16u + (i) * 24u, 24, 0))
#define RP_N ((uint32_t)rp_n)
/* 8.3 build choices, written in by the flash page (found by its first word "WXCF"), like the lists above:
   hide = apps left off the app screen (bit n = app n), flags bit 0 = listen only, locked (no transmit). */
typedef struct { uint32_t magic, hide, flags, spare; } WxCfg;
static const WxCfg wxcfg_ = { 0x46435857u, 0, 0, 0 };
static inline const WxCfg *wxcfg(void)
{
    const WxCfg *p = &wxcfg_;
    __asm__ volatile("" : "+r"(p));
    return p;
}
#define RX_LOCK (wxcfg()->flags & 1u)
#define FW_VER "8.5a"
static uint32_t ch_hide(uint32_t i);
static void pal_load(void);
static uint16_t crc16x(const uint8_t *p, uint32_t n);
#define NCHAN (chx_n ? (uint32_t)chx_n : chtab()->n > CH_MAX ? CH_MAX : chtab()->n)
static const uint16_t steps[] = { 500, 625, 1250, 2500, 10000 };  /* 5, 6.25, 12.5, 25, 100 kHz in 10 Hz units */
static const char step_name[5][9] = { "5 kHz", "6.25 kHz", "12.5 kHz", "25 kHz", "100 kHz" };
#define NSTEPS 5u

#if WX_PAGER
static uint32_t pager_active;
#else
#define pager_active 0u
#endif
static uint32_t mode, freq, ch, fm, sql, mon, rxm, step_i, scanning, is_open, rssi, ptt;
static uint8_t ent_lead;                           /* 8.5: the first digit typed (FM: 8 or 9 = three digits) */
static uint32_t entry, nentry, hi, lo, scan_hold, scan_wait, meter_level;
static uint32_t vtone, vrx, tsq, tone_lost, menu_top;   /* VFO transmit code (vtone) and receive code (vrx, 7.5e): 0 none, 1-50 CTCSS, 51-154 DCS;
                                                            tsq: channels listen for their own code */
static uint32_t vc_n, vc_arr, sq_note;
static uint32_t ap_call, ap_ssid, ap_iv;
static uint8_t ap_fi;                              /* 8.1b: APRS frequency by region, saved in w[3] bits 12-14 */
static const uint32_t ap_fq[6] = { 14439000u, 14480000u, 14517500u, 14457500u, 14464000u, 14557000u };
static const char *const ap_fn[6] = { "N America", "Europe", "Australia", "New Zealand", "Japan/China", "Brazil" };
#define AP_F (ap_fq[ap_fi < 6u ? ap_fi : 0])
static uint32_t tick_seed, tx_plain_, up_s, prio, scan_n, scan_back, trip;
/* Screen light: goes off after a while without a key, to save the battery. bl_i: 0 = 30 s, 1 = 60 s,
   2 = always on, 3 = 15 s. The first key press in the dark only brings the light back. */
static uint32_t bl_i, bl_idle, bl_dark, bl_swallow, no_speak;
static void bl_wake(void)
{
    bl_idle = 0;
    if (bl_dark) {
        bl_dark = 0;
        R32(GPIOA + BSRR) = LCD_BL;
    }
}
static struct { uint32_t f, t; uint16_t level; } act[8];
static uint32_t txing, tx_scans, tx_spent, ptt_low, before_fm, in_menu, menu_i, theme, ab, txp;
/* 7.1 */
static uint32_t saver_off, ps_idle, ps_sleep, ps_win, ps_skip, ps_looked;     /* battery saver: see ps_step() */
static uint32_t scan_grp, klock, rev;              /* scan group (Settings > Scan), keys locked, reverse */
static uint32_t am_on;                             /* the factory's AM set-up is in force */
/* 8.4c: two radio chips. chip_id19 = register 0 read 4819 (the FD6818); cp4819 = this radio is run with that
   chip's own set-up (see rf_start). chip_set is Settings > Chip, which only a radio whose chip reads 4819 can
   change: 0 Auto (its own set-up), 1 the 4829 set-up as up to 8.4. A chip that reads 4829 always gets the 4829
   set-up. rf_band: the band word last written (0xFF: none). chip_set is kept in the offsets page, CHIP_WORD. */
static uint8_t cp4819, chip_set, chip_id19, rf_band;
#define CHIP_WORD 226u                             /* 1 = the set-up of 8.4 on a 4819 radio; anything else = Auto */
static uint8_t vo_dot;                             /* VOR: the shortest tone heard, in 10 ms (0 = 100 ms) */
static uint8_t tx_off, usb_on, vo_st, vo_code, vo_n, aud_lv, wf_row, dmr_on, dmr_n, dmr_k, tl_i;
static uint16_t dmr_last, sm_ref, sm_avg;   /* aud_lv: Settings > Audio, 0 Normal 1 Low 2 High (8.0h) */  /* USB set-up in force; VOR ident decoder (8.0h) */
static char vo_txt[8];
static uint32_t sq_fac, sq_op;                     /* Settings > Sq: 1 = the factory's squelch; its "open" reading here */
static uint32_t wx_f, wx_best, wx_at, wx_last;
static uint8_t wx_on, wx_ph, wx_n, wx_hits, wx_alarm;   /* weather alert: see wx_step() */
static struct { uint32_t mode, ch, freq; } wx_back;
/* 7.2: the repeater the VFO is on (from the list): its shift, tone and call apply while freq == rp_f */
static uint32_t rp_f, rp_tone, rp_i, rp_band, rp_seen, rp_has, rp_cnt, rp_fixed;
static int32_t rp_shift, rp_lat, rp_lon;
static char rp_name[7];
static uint32_t wx_ptt;                           /* the talk button press that ended an alarm is still held */
static void ps_kick(void);
/* 8.4c: the chip does not put a 1 on the data line for the first bit of an answer: the line keeps what the address
   left on it, so the top bit of every even register read 0 (0x30 came back 3FF1 for BFF1, and the counter's low
   word in 0x0E was 327.68 kHz short whenever that bit was set: 146.520 showed as 146.192). The factory's read
   routine (0x0800F3A0) pulls the line up while it listens. So does this one, for the readings that are shown:
   the counter and the Registers page. Everything else reads as before. */
static uint32_t rf_read_up(uint32_t reg)
{
    uint32_t v;
    R32(GPIOC + PUPDR) = (R32(GPIOC + PUPDR) & ~(3u << 28)) | (1u << 28);
    v = rf_read(reg);
    R32(GPIOC + PUPDR) &= ~(3u << 28);
    return v;
}
/* Repeater offsets typed on the radio: one half-word per channel (0..199) and two for the VFO (200 below
   300 MHz, 201 above: a +5 MHz typed on 70 cm must not follow the VFO to 2 m), in kHz
   + 0x8000; 0xFFFF = none typed (a channel then keeps the shift from the channel list, the VFO has none).
   Kept in their own flash page (0x0801F400): past the largest program the loader or an update writes
   (0x0801F000), before the waypoint and settings pages. */
#define OF_PAGE 0x0801F400u
#define OF_VFO  200u
#define OF_MAGIC 0x4F46u                           /* in the page's last half-word once it is ours */
static int32_t of_get(uint32_t i, int32_t dflt)    /* in 10 Hz, like the channel table's shift */
{
    uint32_t v = i < OF_VFO + 2u ? *(volatile const uint16_t *)(OF_PAGE + 2u * i) : 0xFFFFu;
    if (*(volatile const uint16_t *)(OF_PAGE + 1022u) != OF_MAGIC || v == 0xFFFFu)
        return dflt;
    return ((int32_t)v - 0x8000) * 100;
}
static int32_t ch_shift(uint32_t i)
{
    return i < OF_VFO ? of_get(i, CH(i).shift) : CH(i).shift;   /* 8.4: typed offsets for the first 200 only */
}
/* Channels a scan leaves out, marked on the radio (Back during a scan): one bit a channel in the same page,
   half-words 208-220, 0 = leave out, so a fresh page leaves none out. Settings > Skips clears them. */
#define SK_WORD 208u
/* Roger (7.4): what goes out when the talk button is let go. 0 off, 1 a two-tone beep, 2 an MDC1200 burst
   (Motorola's data signal) carrying the radio's ID. The ID is kept in the same page, half-word 224
   (0xFFFF = never set: 1234). Typed in Settings > MDC ID; written to flash when Settings closes. */
#define MDC_WORD 224u
static uint32_t roger, mdc_new, mdc_dirty, mdc_sent, cid, burst, t_mdc, t_neg;
static uint32_t busy_lock, tail_on, vox_lv, vox_hit, vox_tx, wide_rx;   /* 8.0: no talking over a busy channel; tail tone; VOX level 0-5 */
static uint32_t mdc_id(void)
{
    volatile const uint16_t *pg = (volatile const uint16_t *)OF_PAGE;
    if (mdc_dirty)
        return mdc_new;
    return pg[511] == OF_MAGIC && pg[MDC_WORD] != 0xFFFFu ? pg[MDC_WORD] : 0x1234u;
}
static uint32_t sk_get(uint32_t i)
{
    volatile const uint16_t *pg = (volatile const uint16_t *)OF_PAGE;
    return i < 208u && pg[511] == OF_MAGIC && !((pg[SK_WORD + (i >> 4)] >> (i & 15u)) & 1u);
}
/* Automatic repeater offset for the VFO (when none was typed): the usual 2 m pairs, and 70 cm repeaters
   on 440-445 MHz with inputs 5 MHz up. In 10 kHz units. */
static int32_t ars(uint32_t f)
{
    static const uint16_t band[6][2] = { { 14510, 14550 }, { 14600, 14640 }, { 14660, 14700 },
                                         { 14700, 14740 }, { 14760, 14800 }, { 44000, 44500 } };
    static const int32_t sh[6] = { -60000, 60000, -60000, 60000, -60000, 500000 };
    uint32_t r, k = udiv(f, 1000, &r);
    for (uint32_t i = 0; i < 6u; i++)
        if (k >= band[i][0] && k < band[i][1])
            return sh[i];
    return 0;
}
static int32_t vfo_shift(void)
{
    if (rp_f && rp_f == freq)                      /* on a repeater of the list: its own shift */
        return rp_shift;
    return of_get(OF_VFO + (freq >= 30000000u), ars(freq));
}
static void of_fmt(char *b, int32_t s)             /* "+0.600", "-5.000", "+12.500" (MHz) or "Off" */
{
    uint32_t r, a = (uint32_t)(s < 0 ? -s : s), m, k;
    if (!a) {
        b[0] = 'O'; b[1] = 'f'; b[2] = 'f'; b[3] = 0;
        return;
    }
    m = udiv(a, 100000, &r);
    k = udiv(r, 100, &r);
    *b++ = s < 0 ? '-' : '+';
    if (m >= 10u)
        *b++ = (char)('0' + udiv(m, 10, &m));
    *b++ = (char)('0' + m);
    *b++ = '.';
    *b++ = (char)('0' + udiv(k, 100, &k));
    *b++ = (char)('0' + udiv(k, 10, &k));
    *b++ = (char)('0' + k);
    *b = 0;
}
static uint32_t dual, dw_phase, dw_cnt, dw_hit, dw_hold;   /* dual watch: see listen() */
static uint32_t gps_keep, gps_on, tz12;                    /* GPS on all the time; running now; time zone + 12 hours */
static void gps_start(void);
static void gps_stop(void);
static struct { uint32_t mode, ch, freq; } other;   /* the side (A or B) that is not in use */
static const uint16_t themes[] = { 0x2EB7, 0x262B, 0xFE62, 0xF7BE, 0x3C1E };
#define THEME_AU_LIGHT 6u
#define NTHEME 7u                /* 8.5: a sixth, "Studio", when wavexradio.com/studio sent one */

#define TXLED     (1u << 6)                       /* PC6: red lamp */
#define TX_LIMIT  11250u                          /* key scans of 16 ms: 3 minutes */
/* Register 0x36 for low / mid / high power: bias in the top byte, gain below. These are the values the factory
   program uses for a radio without calibration data (bias 100 / 150 / 200, gain D7 for low and FF above).
   Each radio also carries its own calibration in its memory chip, which this firmware does not read, so the
   real output differs a little from radio to radio. */
#define PA_LOW    0x64D7u
#define PA_MID_V  0x96FFu
#define PA_MID_U  0x96FFu
#define PA_HIGH   0xC8FFu
#define MIC_GAIN  0x1Cu                           /* register 0x7D, low six bits: a UV-32's own calibration value
                                                     (8.5; up to 8.4c the chip's start-up value 0x12, which is about 5 dB
                                                     quieter: owners reported that the other side could barely hear them) */
/* 8.5: Settings > Mic, five levels; level 5 is MIC_GAIN. Kept in the offsets page (MIC_WORD, 1-5; else the default). */
#define MIC_DEF   4u
#define MIC_WORD  228u
#define FL_WORD   229u                            /* 8.5: stamp of the build that last started */
#define SND_WORD  230u                            /* 8.5a: Settings > Sound, 1 = WaveX, 2 = DM-32 (else DM-32) */
static uint8_t snd_wx;                             /* 1 = the WaveX audio set-up; 0 = the DM-32's (FD6818B only) */
static uint8_t mic_lv;                             /* 1-5; 0 = the build's default */
#define SND_DM (!cp4819 && !snd_wx)
static uint32_t mic_level(void) { return mic_lv ? mic_lv : SND_DM ? 3u : MIC_DEF; }
static uint32_t mic_gain(void)
{
    static const uint8_t g[5] = { 0x10, 0x13, 0x16, 0x19, MIC_GAIN };
    static const uint8_t dm[5] = { 22, 24, 26, 28, 30 };   /* 8.5a: the DM-32's own five steps, 26 its default */
    return SND_DM ? dm[mic_level() - 1u] : g[mic_level() - 1u];
}

/* The power level really used: the setting, except on GMRS channels 1-7 (462.5625 to 462.7125, the ones
   between the 25 kHz channels), which the GMRS rules limit to 5 W of radiated power: those stay on low.
   A nearly empty battery stays on low too. */
static uint32_t tx_level(uint32_t f)
{
    uint32_t r = 0;
    if (f >= 46255000u && f <= 46272500u)
        udiv(f - 46255000u, 2500, &r);
    if (r || (batt && batt_bar() < 4u))
        return 0;
    return ch_mp & 3u ? (ch_mp & 3u) - 1u : txp;      /* 8.5: the channel's own power, if its list gave one */
}
static uint32_t tx_lvl;                            /* the level this transmission started with (for the screen) */
static uint32_t pa_reg(uint32_t f)
{
    uint32_t p = tx_lvl = tx_level(f);
    return p == 0 ? PA_LOW : p == 1 ? (f < 30000000u ? PA_MID_V : PA_MID_U) : PA_HIGH;
}

/* The frequency a press of the talk button would transmit on: the channel's repeater shift applied,
   or in VFO the VFO offset (both can be typed: hold #). The transmit rules below check this frequency. */
static uint32_t shifted(void)
{
    return mode == M_CH ? freq + (uint32_t)ch_shift(ch) : mode == M_VFO ? freq + (uint32_t)vfo_shift() : freq;
}
/* Reverse (hold Back on the home screen): listen on the repeater's input and talk on its output, to hear
   whether the other station can be reached directly. Any change of channel or frequency ends it. */
static uint32_t tx_freq(void)
{
    return st_txf ? st_txf : rev ? freq : shifted();
}
static uint32_t rxf(void)                          /* the frequency really listened on */
{
    return rev && mode != M_FM ? shifted() : freq;
}

/* Transmit is allowed inside the US amateur 2 m and 70 cm bands, exactly on the GMRS 462 MHz
   channels (1-7 and 15-22: 462.5500 to 462.7250 in 12.5 kHz steps) and on the eight GMRS
   repeater inputs (467.5500 to 467.7250 in 25 kHz steps). Not on the 467 MHz channels 8-14,
   which are limited to half a watt, and not on channels marked as listen-only. */
static uint32_t tx_band_ok(uint32_t f)
{
    uint32_t r;
    if ((f >= 14400000u && f <= 14800000u) || (f >= 22200000u && f <= 22500000u) || (f >= 42000000u && f <= 45000000u))
        return 1;                                  /* 8.0h: 1.25 m (222-225) added, experimental */
    if ((wxcfg()->flags & 2u) && ((f >= 13600000u && f <= 17400000u) || (f >= 22000000u && f <= 26000000u) || (f >= 40000000u && f <= 52000000u)))
        return 1;                                  /* 8.3: the factory's own range, only in builds whose owner chose it */
    if (f >= 46255000u && f <= 46272500u) {
        udiv(f - 46255000u, 1250, &r);
        return r == 0;
    }
    if (f >= 46755000u && f <= 46772500u) {
        udiv(f - 46755000u, 2500, &r);
        return r == 0;
    }
    return 0;
}
static uint32_t tx_ok(void)
{
    if (pager_active || tx_off || RX_LOCK || mode == M_FM || (mode == M_CH && (CH(ch).flags & CH_NOTX)))
        return 0;
    return tx_band_ok(tx_freq());
}

static uint32_t is_am(void)
{
    return RXM == 3u || (RXM == 0u && ((freq >= 10800000u && freq < 13700000u) || (freq >= 22500000u && freq < 40000000u)));   /* Auto: AM in the air band and the military air band */
}

/* The CTCSS tone in use: the channel's own in channel mode, the chosen one in VFO. 0 = none.
   The VFO's choice (vtone): 1-50 a CTCSS tone, 51-154 a DCS code from the table below (7.4). */
static uint32_t cur_tone(void)
{
    uint32_t t = mode == M_CH ? CH(ch).tone : mode == M_VFO ? (rp_f && rp_f == freq && rp_tone ? rp_tone : vtone) : 0;
    if (st_txf)
        t = st_tn;
    return t <= 50u ? t : 0;
}
#define NDCS 104u
static const uint16_t dcs_codes[NDCS] = {          /* the 104 standard DCS codes, written in octal */
    0023, 0025, 0026, 0031, 0032, 0036, 0043, 0047, 0051, 0053, 0054, 0065, 0071, 0072, 0073, 0074,
    0114, 0115, 0116, 0122, 0125, 0131, 0132, 0134, 0143, 0145, 0152, 0155, 0156, 0162, 0165, 0172,
    0174, 0205, 0212, 0223, 0225, 0226, 0243, 0244, 0245, 0246, 0251, 0252, 0255, 0261, 0263, 0265,
    0266, 0271, 0274, 0306, 0311, 0315, 0325, 0331, 0332, 0343, 0346, 0351, 0356, 0364, 0365, 0371,
    0411, 0412, 0413, 0423, 0431, 0432, 0445, 0446, 0452, 0454, 0455, 0462, 0464, 0465, 0466, 0503,
    0506, 0516, 0523, 0526, 0532, 0546, 0565, 0606, 0612, 0624, 0627, 0631, 0632, 0654, 0662, 0664,
    0703, 0712, 0723, 0731, 0732, 0734, 0743, 0754
};
/* The DCS code in use (its octal digits as a number, e.g. 023 = 0x13): the channel's own, or the VFO's.
   0 = none. A repeater of the REPEAT list with a CTCSS tone overrides the VFO's choice, as for tones. */
static uint32_t cur_dcs(void)
{
    if (st_txf)
        return 0;
    if (mode == M_CH)
        return CH(ch).dcs;
    if (mode == M_VFO && vtone > 50u && vtone <= 50u + NDCS && !(rp_f && rp_f == freq && rp_tone))
        return dcs_codes[vtone - 51u];
    return 0;
}
/* What the squelch listens for (7.5e): in VFO the receive code of Settings > CTCSS / DCS, which need not
   be the one sent; a channel listens for its own code when Settings > CTCSS > Ch squelch is on. */
static uint32_t rx_tone(void)
{
    if (mode == M_CH)
        return tsq ? cur_tone() : 0;
    return mode == M_VFO && vrx && vrx <= 50u ? vrx : 0;
}
static uint32_t rx_dcs(void)
{
    if (mode == M_CH)
        return tsq ? CH(ch).dcs : 0;
    return mode == M_VFO && vrx > 50u && vrx <= 50u + NDCS ? dcs_codes[vrx - 51u] : 0;
}
/* The chip's sub-audible code registers for a DCS code, as the factory routine 0x08002358 writes them for
   transmit and for receive alike: 0x51 = CDCSS on (0xA000) with the factory's level, 0x07 = the 134.4 bit/s
   rate, then the 23-bit Golay word in two halves into 0x08 (bit 15 picks the half). */
static void dcs_regs(uint32_t code)
{
    uint32_t data = 0x800u | code, g = data << 11;
    for (int32_t i = 11; i >= 0; i--)
        if (g & (1u << (i + 11)))
            g ^= 0xC75u << i;
    rf_write(0x51, 0xA0B3);
    rf_write(0x07, 0x0AD7);
    rf_write(0x08, data);
    rf_write(0x08, 0x8000u | (g & 0x7FFu));
}

/* Auto tone: while a signal is heard, the chip's measure of its sub-tone (register 0x68: bit 15 clear =
   found, low 13 bits = Hz x 20.65) is matched to the 50 standard tones; three equal looks in a row and it
   is kept for that frequency. Transmit then sends it when the channel or VFO has no tone of its own. */
static uint32_t at_tone, at_f, at_last, at_hits, at_tick, ad_code, ad_f, ad_last, ad_hits, at_off;   /* at_off (8.0): auto tone / DCS off */
static uint32_t tx_tone(void)
{
    uint32_t t = cur_tone();
    if (!t && at_tone && at_f == freq && mode != M_FM && !cur_dcs())
        t = at_tone;
    return t;
}

/* The audio path is the same for FM and the air band's AM, as in the factory program (its table at 0x0801658A
   has no AM entry); what makes AM there is in rf_tune(). Up to 7.0 this wrote 0x6742 for AM, a guess from
   another radio's chip notes: that way is kept for Settings > Receive > AM, so the two can be compared on
   the radio (Auto in the air band = the factory's way). */
static void rf_audio(uint32_t on)
{
    uint32_t af = !on ? 0u : RXM == 3u || (cp4819 && is_am()) ? 7u : RXM == 4u ? 5u : 1u;   /* 4819: AM by the audio type alone */
    rf_write(0x47, (cp4819 ? 0x6040u : 0x6042u) | (af << 8));
}

static void squelch(uint32_t open)
{
    is_open = open;
    if (open) {
        R32(GPIOC + BSRR) = LAMP;
        rf_audio(1);
        R32(GPIOC + BSRR) = SPK;
    } else {
        R32(GPIOC + BRR) = SPK;
        rf_audio(0);
        R32(GPIOC + BRR) = LAMP;
    }
}

/* ---- squelch: two kinds (Settings > Sq) -----------------------------------------------------------
   CLASSIC (as up to 7.0, the default): the signal reading (register 0x67) against 78 + 12 x level, the same
   on every band; open after 2 looks, closed after 6 looks 8 below.
   FACTORY (7.3): the radio chip decides, exactly as in the factory program. Its test (routine 0x0800E1C8) is
   just "register 0x0C bit 1", counted 5 times in a row to open (0x0800E662) and 10 times without to close
   (0x0800E8DC). The chip weighs the reading against register 0x78 (open << 8 | close) AND how noisy the
   demodulated audio is (registers 0x4F, 0x4D, 0x4E), so wide-band noise that reads strong does not open
   it. Thresholds: 0x73 + level minus a correction per band from the radio's calibration (the routine
   0x0800F4D0, swept in the emulator with this radio's calibration: cal/rxcap.py); below 130 MHz and on
   180-200 MHz 0x72 / 0x6F at any level. Levels 1-9 are the factory's own 1-9.
   Why: owners report the factory radio quiet at level 1-2 on every frequency while Classic needs 3 on one
   and 7 on another, and its meter shows noise all the time (2026-12-03). Noise reads strong on some bands;
   only the chip's noise test tells it from a signal.
   7.1 also used the chip's decision but added "or the reading alone is 6 dB over the threshold": that
   second door opens on exactly such noise, the likely reason 7.1 was worse on the radio. No such door here. */
#define SQ_TH (78u + sql * 12u)
static uint32_t sq_fth(uint32_t f, uint32_t *r4f, uint32_t *cl)    /* factory "open" reading for f at the level set */
{
    static const struct { uint16_t below; uint8_t corr, nz; } t[] = {      /* MHz, correction (255: fixed), noise set */
        { 130, 255, 0 }, { 150, 10, 1 }, { 155, 8, 1 }, { 165, 6, 1 }, { 170, 4, 1 }, { 180, 2, 1 }, { 200, 255, 0 },
        { 225, 8, 1 }, { 230, 10, 1 }, { 245, 12, 1 }, { 250, 16, 1 }, { 255, 18, 1 }, { 265, 20, 1 }, { 300, 0, 1 },
        { 350, 0, 0 }, { 355, 37, 0 }, { 360, 36, 0 }, { 365, 35, 0 }, { 400, 34, 0 }, { 450, 30, 2 }, { 460, 28, 2 },
        { 470, 26, 2 }, { 0xFFFF, 25, 2 }
    };
    uint32_t r, mhz = udiv(f, 100000, &r), i = 0;
    while (mhz >= t[i].below)
        i++;
    if (cl)
        *cl = t[i].corr == 255u ? 3u : 1u;         /* how far below "open" the chip's "close" sits */
    if (r4f)
        *r4f = t[i].nz == 0 ? 0x2F2Eu : t[i].nz == 1u ? 0x2827u : 0x2928u;
    return t[i].corr == 255u ? 0x72u : 0x73u + (sql ? sql : 1u) - t[i].corr;
}
static void sq_set(uint32_t f)                     /* the chip's squelch registers for f */
{
    uint32_t r4f = 0x2F2Eu, d = 0;
    if (!sq_fac) {                                 /* Classic: the chip's own squelch is not used; as up to 7.2 */
        rf_write(0x78, 0x5046);
        rf_write(0x4F, 0x2F2E);
        return;
    }
    sq_op = sq_fth(f, &r4f, &d);
    rf_write(0x78, (sq_op << 8) | (sq_op - d));
    rf_write(0x4F, cp4819 ? 0x302Fu : r4f);          /* 8.4c: the 4819 keeps the noise word of its own start-up list */
}
static uint32_t sq_seen(uint32_t r)                /* one look: a signal? r = the reading just taken */
{
    return sq_fac ? (rf_read(0x0C) >> 1) & 1u : r >= SQ_TH;
}
static uint32_t sq_look(uint32_t f)                /* by reading alone (range scan, "channel busy"): from where it counts */
{
    return sq_fac ? sq_fth(f, 0, 0) + 24u : SQ_TH;
}

/* 8.4: the frequency the factory way (0x0800ED9C): moved by the radio's crystal trim from its calibration (memory
   chip 0xF216, 0-16, 8 = none; read at start-up by chx_init), 0.5 ppm a step, from the table at 0x08016578. */
static uint8_t xt_x;                               /* the trim XOR 8, so that 0 (a fresh start) means 8 */
#define xt_i (xt_x ^ 8u)
/* 8.4c: the FD6818 (4819) is told its band before every frequency: registers 0x1A and 0x40, first match from the
   top, nothing below 16 MHz. The values are from RadioFoundry's hardware notes on the Baofeng DM-32, which has
   the same chip. */
static const struct { uint16_t mhz, r1a, r40; } bandw[11] = {
    { 740, 0x1F80, 0x3AF0 }, { 370, 0x2F50, 0x39F0 }, { 260, 0x9F30, 0x385C }, { 185, 0x3F48, 0x38F0 },
    { 124, 0xAF28, 0x375C }, { 93, 0x4F44, 0x37F0 }, { 62, 0xBF24, 0x365C }, { 47, 0x5F42, 0x36F0 },
    { 31, 0xCF22, 0x355C }, { 24, 0x6F41, 0x35F0 }, { 16, 0xDF21, 0x345C } };
static void rf_freq(uint32_t f)
{
    uint32_t r, d = xt_i > 8u ? xt_i - 8u : 8u - xt_i;
    if (cp4819) {
        uint32_t b = 0;
        while (b < 11u && f < bandw[b].mhz * 100000u)
            b++;
        if (b < 11u && b != rf_band) {             /* only when the band changes (a sweep stays quick) */
            rf_band = (uint8_t)b;
            rf_write(0x1A, bandw[b].r1a);
            rf_write(0x40, bandw[b].r40);
        }
    }
    d = udiv(f * d, 2000000u, &r);                 /* 0.5 ppm a step (8.5: written so that it cannot overflow) */
    f = xt_i > 8u ? f + d : f - d;
    rf_write(0x38, f & 0xFFFFu);
    rf_write(0x39, f >> 16);
}

/* What the factory receive set-up (0x0800E2E8) writes, in its order. */
static void rf_tune(void)
{
    uint32_t f = rxf(), am = is_am() && RXM != 3u;
    rf_write(0x37, cp4819 ? 0x1F0Fu : 0x9F1Fu);
    if (!cp4819 && !snd_wx)                        /* 8.5a: the DM-32's FD6818B audio words (its stock FM table) */
        rf_write(0x48, 0xB000u | (0x38u << 4) | (aud_lv == 1u ? 2u : aud_lv == 2u ? 12u : 6u));
    else
        rf_write(0x48, 0xB000u | (40u << 4) | (aud_lv == 1u ? 5u : aud_lv == 2u ? 15u : 9u));   /* receive level (8.0h: was 15 always) */
    rf_write(0x30, 0x0000);
    rf_freq(f);
    rf_write(0x43, RXM >= 2u && RXM != 3u ? 0x4048u : 0x3028u);  /* narrow receive filter for NFM and USB (the factory's two values) */
    sq_set(f);
    if (rx_dcs()) {                               /* DCS squelch (7.4): the chip is told which code to look for;
                                                     found = 0x0C bit 10, as the factory's check 0x0800F188 reads it */
        dcs_regs(rx_dcs());
        rf_write(0x52, 0x0049);
    } else if (rx_tone()) {                       /* tone squelch: the chip is told which tone to look for */
        const uint16_t *t = tone_regs[rx_tone() - 1u];
        rf_write(0x51, t[1]);
        rf_write(0x07, t[2]);
        rf_write(0x07, t[3]);
        rf_write(0x52, t[4]);
    } else if (f >= 10800000u && f < 11800000u) {  /* VOR / localizer (8.0h): the tone detector on 1020 Hz,
                                                     found as four times 255 Hz like the weather alert's 1050 Hz */
        rf_write(0x51, 0x944A);
        rf_write(0x07, 0x1492);
        rf_write(0x52, 0x0049);
    } else {
        rf_write(0x51, 0x9000);
        rf_write(0x07, 0x0471);
        rf_write(0x07, 0x21CD);
        rf_write(0x52, 0x0049);
    }
    tone_lost = 0;
    if (!cp4819) {                                 /* the 4819 goes from idle straight to receive */
        rf_write(0x25, 0xADA0);
        rf_write(0x30, 0x0200);
    }
    rf_write(0x30, vox_lv ? 0xBFF5u : 0xBFF1u);      /* VOX: the microphone stays heard while listening */
    if (vox_lv) {
        static const uint16_t von[5] = { 0x1A0, 0x130, 0xD0, 0x90, 0x60 };   /* level 1 needs a loud voice, 5 a soft one */
        uint32_t on = von[vox_lv - 1u];
        rf_write(0x46, (20u << 11) | on);
        rf_write(0x79, (3u << 11) | (on - (on >> 2)));
        rf_write(0x7A, (4u << 12) | 0x089Au);       /* let go after about half a second of quiet */
        rf_write(0x31, rf_read(0x31) | 4u);
    } else
        rf_write(0x31, rf_read(0x31) & ~4u);
    if (am != am_on) {                             /* AM the factory's way (its routine 0x08001E4C, run in the
                                                      emulator: four writes for the air band, four to go back) */
        am_on = am;
        if (!cp4819) {
            rf_write(0x31, (rf_read(0x31) & 0xFFFEu) | am);
            rf_write(0x42, am ? 0x6F5Cu : 0x6B5Au);
            rf_write(0x2A, am ? 0x7434u : 0x7400u);
            rf_write(0x2B, am ? 0x0500u : 0x0000u);
        }
    }
    if (!cp4819 && !am_on) {                       /* 8.5a: FM audio words, the DM-32's or WaveX's */
        rf_write(0x2A, snd_wx ? 0x7400u : 0x6600u);
        rf_write(0x2B, snd_wx ? 0x0000u : 0xC000u);
        rf_write(0x7E, snd_wx ? 0x303Eu : 0x302Eu);
    }
    if ((RXM == 4u) != usb_on) {                   /* USB (8.0h), as the UV-K5 firmware: zero IF, no AFC */
        usb_on = RXM == 4u;
        rf_write(0x3D, usb_on ? 0u : 0x2AABu);
        rf_write(0x73, usb_on ? rf_read(0x73) | 0x10u : rf_read(0x73) & ~0x10u);
    }
    R32(GPIOC + BRR) = RX_A | RX_B | TX_A | TX_B;
    R32(GPIOC + BSRR) = f < 30000000u ? RX_A : RX_B;        /* PC0 = VHF path, confirmed on the radio */
    rf_write(0x21, 0x06D8);                        /* DTMF detector, as the open UV-K5 firmware sets it */
    rf_write(0x24, 0xC17F);
    if (is_open)
        rf_audio(1);
    hi = lo = 0;
    dw_phase = 0;
}

static void rf_start(void)
{
    R32(GPIOC + BRR) = RX_A | RX_B | TX_A | TX_B | SPK | LAMP | RF_SCK | RF_SDA;
    R32(GPIOC + BSRR) = RF_SCN;
    for (uint32_t i = 0; i < 5; i++)
        make_output(GPIOC, i);
    R32(GPIOC + BRR) = TXLED;
    make_output(GPIOC, 6);
    make_output(GPIOC, 7);
    for (uint32_t i = 13; i < 16; i++)
        make_output(GPIOC, i);
    delay_ms(50);
    {
        /* The FD6818's start-up (register 0 reads 4819): reset, then the values RadioFoundry's hardware notes give
           for this chip in the Baofeng DM-32, which the open UV-K5 firmware (the same chip family) uses too:
           supply, gain tables, PLL, band threshold, and the DM-32's 0x25 and 0x77. Microphone register as on the
           UV-K5 (this radio's microphone sits on the chip, as there). The squelch glitch words are this firmware's own, the same on both chips. The
           tone-dialling table (0x09) comes from the list below, the same sixteen values. Audio level, band
           words, deviation and the rest are set where they are used. */
        static const uint8_t fd18[] = {
            0x00,0x80,0x00, 0x00,0x00,0x00, 0x37,0x1D,0x0F,
            0x13,0x03,0xBE, 0x12,0x03,0x7B, 0x11,0x02,0x7B, 0x10,0x00,0x7A, 0x14,0x00,0x19, 0x49,0x2A,0x38, 0x7B,0x84,0x20,
            0x1F,0x54,0x54, 0x25,0xC1,0xBA, 0x77,0x88,0xEF, 0x3E,0xA0,0x37, 0x19,0x10,0x41, 0x7D,0xE9,0x40,
            0x4D,0xA0,0x15, 0x4E,0x5C,0x10 };
        const uint8_t *t;
        uint32_t n;
        for (uint32_t i = 0; i < sizeof rf_init_seq; i += 3) {    /* first exactly what 8.4 (and the factory) writes */
            if (rf_init_seq[i] == 0xFFu)
                rf_write(0x40, (rf_read(0x40) & 0xF000u) | 0x050Au);
            else
                rf_write(rf_init_seq[i], ((uint32_t)rf_init_seq[i + 1] << 8) | rf_init_seq[i + 2]);
        }
        chip_id19 = rf_read(0) == 0x4819u;         /* then which chip it is: only a 4819 is set up again */
        cp4819 = chip_id19 && chip_set != 1u;      /* a chip that reads 4829 never gets the 4819's values */
        rf_band = 0xFF;
        for (uint32_t pass = cp4819 ? 0u : 2u; pass < 2u; pass++) {
            if (!pass)
                t = fd18, n = sizeof fd18;
            else
                t = rf_init_seq, n = sizeof rf_init_seq;
            for (uint32_t i = 0; i < n; i += 3) {
                if (cp4819 && pass && t[i] != 0x09u)   /* of the 4829's list the 4819 only gets the 0x09 table */
                    continue;
                if (t[i] == 0xFFu)
                    rf_write(0x40, (rf_read(0x40) & 0xF000u) | 0x050Au);
                else
                    rf_write(t[i], ((uint32_t)t[i + 1] << 8) | t[i + 2]);
            }
        }
    }
    am_on = 2;                                     /* 8.0h: the first rf_tune() writes the FM audio filters (0x2B etc.) */
    rf_audio(0);                                   /* audio muted until the squelch opens */
}

/* Transmit on: the factory sequence (0x0800E4B4 -> 0x0800F7C0) for a plain FM channel without tones. */
static void t_bg_stop(void);
static uint16_t tx_r40;                           /* 8.5: 0x40 as it was before talking */
static void tx_start(void)
{
    if (pager_active) return;
    t_bg_stop();                                   /* background text listening off before talking */
    uint32_t f = tx_freq();
    if (ps_sleep) {                                /* the chip was napping (battery saver): up first */
        ps_sleep = 0;
        rf_write(0x37, cp4819 ? 0x1D0Fu : 0x9D1Fu);
        delay_ms(10);
    }
    ps_idle = 0;
    scanning = 0;
    dw_phase = 0;
    if (is_open)
        squelch(0);
    R32(GPIOC + BRR) = SPK;                        /* nothing from the radio's own speaker while talking */
    rf_audio(0);
    if (!cp4819) {
        rf_write(0x31, rf_read(0x31) & 0xFFFEu);
        rf_write(0x42, 0x6B5A);
        rf_write(0x2A, snd_wx ? 0x7400u : 0x6600u);
        rf_write(0x2B, snd_wx ? 0x0000u : 0xC000u);
    }
    am_on = 0;                                     /* those four were "AM off"; rf_tune() sets it again after */
    if (usb_on) {
        usb_on = 0;
        rf_write(0x3D, 0x2AAB);
        rf_write(0x73, rf_read(0x73) & ~0x10u);
    }
    rf_write(0x70, 0x0000);
    R32(GPIOC + BRR) = RX_A | RX_B | TX_A | TX_B;
    rf_write(0x37, cp4819 ? 0x1D0Fu : 0x9D1Fu);
    rf_write(0x30, 0x0000);
    rf_freq(f);
    rf_write(0x43, RXM == 2u ? 0x4048u : 0x3028u); /* 8.5: NFM transmits narrow too (12.5 kHz filter), as the stock radio */
    if (cp4819) {                                  /* the band word in 0x40 gives way to the deviation while talking */
        rf_write(0x40, 0x34EA);
        rf_band = 0xFF;                            /* so the next receive set-up writes the band words again */
    } else
        rf_write(0x30, rf_read(0x30) | 4u);
    tx_r40 = rf_read(0x40);
    if (SND_DM)                                    /* 8.5a: the DM-32's transmit deviation word */
        rf_write(0x40, 0x34EA);
    if (RXM == 2u) {                               /* narrow: half the deviation (2.5 kHz instead of 5) */
        uint32_t d = rf_read(0x40);
        rf_write(0x40, (d & 0xF000u) | ((d & 0x0FFFu) >> 1));
    }
    rf_write(0x51, 0x0000);
    rf_write(0x52, rf_read(0x52) & 0x1FFFu);
    rf_write(0x51, 0x0000);
    if (tx_plain_)
        ;
    else if (cur_dcs()) {                         /* DCS: the standard 23-bit code word (channel or VFO) */
        dcs_regs(cur_dcs());
        rf_write(0x51, 0x8333);                    /* transmit: code sent positive (bit 13 clear), as UV-K5 radios send it */
    }
    else if (tx_tone()) {                       /* sub-tone, as the factory routine 0x08002358 sets it */
        const uint16_t *t = tone_regs[tx_tone() - 1u];
        rf_write(0x51, t[1]);
        rf_write(0x07, t[2]);
        rf_write(0x07, t[3]);
        rf_write(0x52, t[4]);
    }
    rf_write(0x7D, (!cp4819 && !snd_wx ? 0xE340u : (rf_read(0x7D) & 0xFFC0u)) | mic_gain());   /* 8.5a: the DM-32's mic word */
    if (SND_DM)
        rf_write(0x50, 0xBB20);                    /* 8.5a: the DM-32 mutes the mic across the switch, then opens it */
    if (!cp4819)
        rf_write(0x30, 0x0200);
    rf_write(0x30, 0xC1FE);
    if (SND_DM)
        rf_write(0x50, 0x3B20);
    if (cp4819)
        rf_write(0x50, 0x3B18);                    /* microphone path open, as the DM-32 notes have it after switching */
    rf_write(0x36, pa_reg(f));
    R32(GPIOC + BSRR) = (f < 30000000u ? TX_B : TX_A) | TXLED;      /* factory: PC2 for VHF, PC1 for UHF */
    txing = 1;
    tx_scans = 0;
    if (burst) {                                   /* 1750 Hz for half a second, from tone generator 1 */
        rf_write(0x30, 0xC3FA);
        rf_write(0x70, 0xC200);
        rf_write(0x71, 18068);
        delay_ms(500);
        rf_write(0x70, 0x0000);
        rf_write(0x30, 0xC1FE);
    }
}

/* MDC1200 packet: preamble, the 40-bit sync 07 09 2A 44 6F, then op, arg, ID (high byte first), CRC-16
   (reflected 0x8408, start 0, inverted; low byte first), a status byte, 7 bytes of rate-1/2 K=7 code
   (taps 0, 2, 5, 6), the 14 bytes interleaved (16-bit stride), and every bit sent as "same / changed"
   against the one before. Built as the open MDC1200 encoders do it; checked against their test vectors
   (01 80 1234 -> CRC 2E3E, code 6580A862DD8808). 22 bytes. */
static uint32_t mdc_build(uint8_t *p, uint32_t op, uint32_t arg, uint32_t id)
{
    static const uint8_t head[8] = { 0x00, 0x00, 0x00, 0x07, 0x09, 0x2A, 0x44, 0x6F };
    uint8_t d[14], lb[112];
    uint32_t c = 0, sr = 0, k = 0, prev = 0;
    d[0] = (uint8_t)op;
    d[1] = (uint8_t)arg;
    d[2] = (uint8_t)(id >> 8);
    d[3] = (uint8_t)id;
    for (uint32_t i = 0; i < 4u; i++) {
        c ^= d[i];
        for (uint32_t j = 0; j < 8u; j++)
            c = (c & 1u) ? (c >> 1) ^ 0x8408u : c >> 1;
    }
    c ^= 0xFFFFu;
    d[4] = (uint8_t)c;
    d[5] = (uint8_t)(c >> 8);
    d[6] = 0;
    for (uint32_t i = 0; i < 7u; i++) {
        uint32_t o = 0;
        for (uint32_t j = 0; j < 8u; j++) {
            sr = ((sr << 1) | ((d[i] >> j) & 1u)) & 0x7Fu;
            o |= (((sr >> 6) ^ (sr >> 5) ^ (sr >> 2) ^ sr) & 1u) << j;
        }
        d[i + 7u] = (uint8_t)o;
    }
    for (uint32_t i = 0; i < 14u; i++)
        for (uint32_t j = 0; j < 8u; j++) {
            lb[k] = (uint8_t)((d[i] >> j) & 1u);
            k += 16u;
            if (k >= 112u)
                k -= 111u;
        }
    for (uint32_t i = 0; i < 8u; i++)
        p[i] = head[i];
    for (uint32_t i = 0; i < 14u; i++) {
        uint32_t o = 0;
        for (uint32_t j = 0; j < 8u; j++)
            o |= (uint32_t)lb[i * 8u + j] << (7u - j);
        p[8u + i] = (uint8_t)o;
    }
    for (uint32_t i = 0; i < 22u; i++) {
        uint32_t o = 0;
        for (int32_t j = 7; j >= 0; j--) {
            uint32_t b = (p[i] >> j) & 1u;
            if (b != prev)
                o |= 1u << j;
            prev = b;
        }
        p[i] = (uint8_t)(o ^ 0xFFu);
    }
    return 22;
}

/* The roger, while still transmitting: the microphone is switched off first.
   Beep: 1540 Hz then 1310 Hz, 80 ms each, from the chip's tone generator (the sub-tone stays on).
   MDC1200: the chip's data modem in its 1200/1800 Hz mode (0x58 = 0x3C03), 4 preamble bytes and an empty
   sync of its own, the packet low byte first into the FIFO (as the TEXT app sends), "PTT ID" 01 80 with
   the radio's ID, about 200 ms; no sub-tone under it (as the open UV-K5 firmware sends it). */
static void roger_out(void)
{
    uint32_t r50 = rf_read(0x50);
    rf_write(0x50, 0xBB20);                        /* transmit audio muted while switching */
    rf_write(0x30, 0xC3FA);                        /* microphone off; tones / modem feed the transmitter */
    if (roger == 1u) {
        static const uint16_t std[4] = { 1540, 80, 1310, 80 };
        const uint16_t *nt = std;
        uint32_t n = 2, r;
        if (stu_nr) {                              /* 8.5: Studio's own roger, up to 8 notes */
            n = stu_nr;
            nt = xr(STU_BASE + 0x98u, n * 4u, 0);
        }
        rf_write(0x70, 0xC200);                    /* tone 1 on, gain 66 (as the APRS sender) */
        for (uint32_t i = 0; i < n; i++, nt += 2) {
            if (nt[0]) {
                rf_write(0x71, udiv(nt[0] * 103244u + 5000u, 10000u, &r));   /* Hz x 10.3244 */
                rf_write(0x50, 0x3B20);
            } else
                rf_write(0x50, 0xBB20);
            delay_ms(nt[1] < 500u ? nt[1] : 500u);
        }
        rf_write(0x50, 0xBB20);
        rf_write(0x70, 0x0000);
    } else if (roger == 2u) {
        uint8_t pk[22];
        uint32_t n = mdc_build(pk, 0x01, 0x80, mdc_id()), done = 0;
        uint32_t r40 = rf_read(0x40), r2b = rf_read(0x2B), r51 = rf_read(0x51);
        rf_write(0x51, 0x0000);
        rf_write(0x40, (r40 & 0xF000u) | 1050u);   /* the modem's deviation */
        rf_write(0x2B, 0x0005);                    /* transmit high-pass and pre-emphasis off for the tones */
        rf_write(0x58, 0x3C03);
        rf_write(0x72, 12389);                     /* 1200 bit/s */
        rf_write(0x70, 0x00E0);
        rf_write(0x5D, (n - 1u) << 8);
        rf_write(0x5A, 0x0000);
        rf_write(0x5B, 0x0000);
        rf_write(0x5C, 0x5625);                    /* the modem's own CRC off */
        rf_write(0x59, 0xC038);                    /* FIFOs cleared; 4 preamble bytes, 4-byte sync */
        rf_write(0x59, 0x0038);
        for (uint32_t i = 0; i < n; i += 2u)
            rf_write(0x5F, ((uint32_t)pk[i + 1u] << 8) | pk[i]);
        rf_write(0x02, 0);
        rf_write(0x3F, 0x8000);                    /* tell when the packet has gone */
        rf_write(0x50, 0x3B20);
        rf_write(0x59, 0x0838);                    /* send */
        for (uint32_t i = 0; !done && i < 80u; i++) {
            delay_ms(4);
            if (rf_read(0x0C) & 1u) {
                rf_write(0x02, 0);
                done = (rf_read(0x02) >> 15) & 1u;
            }
        }
        delay_ms(10);
        rf_write(0x59, 0x0038);
        rf_write(0x3F, 0x0000);
        rf_write(0x70, 0x0000);
        rf_write(0x58, 0x0000);
        rf_write(0x40, r40);
        rf_write(0x2B, r2b);
        rf_write(0x51, r51);
        mdc_sent += done;
    }
    rf_write(0x50, r50);
}

static void tail_out(void)                         /* 8.0: 200 ms of tail before the carrier drops, so squelches shut clean */
{
    if (!tail_on || !txing || tx_plain_)
        return;
    if (cur_dcs())
        rf_write(0x52, 0x828Fu);                    /* DCS: the 134.4 Hz turn-off tone */
    else if (tx_tone())
        rf_write(0x07, 0x046Fu);                    /* CTCSS: 55 Hz (1135 = 55 x 20.64), the tail radios like
                                                       this one listen for: the factory sets 55 Hz (0x21CD) as
                                                       the receive tail detector */
    else {                                          /* 8.5: no tone set: the 55 Hz tail anyway, so radios with tail
                                                       elimination shut without the noise burst (tested on a Quansheng) */
        rf_write(0x51, 0x904Au);
        rf_write(0x07, 0x046Fu);
    }
    delay_ms(200);
}
static void tx_stop(void)
{
    rf_write(0x36, 0x007F);                       /* power stage off first */
    R32(GPIOC + BRR) = TX_A | TX_B | TXLED;
    rf_write(0x30, 0x0000);
    if (!cp4819)
        rf_write(0x40, tx_r40);                    /* 8.5: the wide deviation back (a narrow transmission halved it) */
    txing = 0;
    rf_tune();
}

static uint32_t fmw_off, fmw_open, fmw_hi, fmw_lo, fmw_hold;   /* FM watch: off (setting), a voice on the other side is playing */
static void fm_watch_arm(void);
static void fm_tune(void)
{
    uint32_t idx = fm - 650u;                      /* fm is in 100 kHz steps; the factory routine does the same */
    fm_write(0x02, FM_REG2);
    if (idx >= 110u)
        fm_write(0x03, ((idx - 110u) << 6) | 0x18u);
    else {
        fm_write(0x07, 0x0202);
        fm_write(0x03, (idx << 6) | 0x1Cu);
    }
    fm_write(0x05, 0x00EF);
    delay_ms(60);
    if (fmw_open)                                  /* a voice is playing: the music stays quiet */
        fm_write(0x02, FM_REG2 & ~0x4000u);
    else
        R32(GPIOC + BSRR) = SPK;
}

static void fm_on(void)
{
    squelch(0);
    rf_write(0x30, 0x0000);                        /* radio chip idle while the FM chip plays */
    R32(GPIOA + BRR) = FM_SEL;
    delay_ms(20);
    fm_dev = 0;
    fm_write(0x02, 0x0002);
    if (fm_nak) {                                  /* nobody at 0x60: the chip sits at its standard address */
        fm_dev = 1;
        fm_write(0x02, 0x0002);
    }
    delay_ms(10);
    fm_write(0x02, FM_REG2);
    delay_ms(10);
    for (uint32_t i = 0; i < sizeof fm_init_seq / sizeof fm_init_seq[0]; i += 2)
        fm_write(fm_init_seq[i], fm_init_seq[i + 1]);
    fm_tune();
    fm_watch_arm();                                /* the radio chip listens on the other side meanwhile */
}

static void fm_off(void)
{
    if (fmw_open) {                                /* leaving FM while a voice played: that ends too */
        fmw_open = 0;
        squelch(0);
    }
    R32(GPIOC + BRR) = SPK;
    fm_write(0x02, FM_REG2 & 0xBFFEu);
    delay_ms(10);
    R32(GPIOA + BSRR) = FM_SEL;
}

/* ---- the screen ----------------------------------------------------------------------------- */
#define Y_NAME  62u
#define Y_FREQ  38u
#define Y_CHIP  112u
#define Y_METER 150u
#define Y_INFO  172u
#define Y_RX    196u

#include "fontfrq.h"
static const uint8_t cut8[6] = { 5, 3, 2, 1, 1, 0 };

static const uint8_t cut12[9] = { 9, 6, 5, 4, 3, 2, 1, 1, 1 };
static void rr(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color, const uint8_t *cut, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        lcd_rect(x + cut[i], y + i, w - 2u * cut[i], 1, color);
        lcd_rect(x + cut[i], y + h - 1u - i, w - 2u * cut[i], 1, color);
    }
    lcd_rect(x, y + n, w, h - 2u * n, color);
}
static void rbox(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color)   /* radius 8 */
{
    rr(x, y, w, h, color, cut8, 6);
}
#define rcard(x, y, w, h, c) rr(x, y, w, h, c, cut12, 9)

static void text_c(const Font *f, uint32_t y, const char *s, uint32_t fg, uint32_t bg)   /* centred */
{
    uint32_t n = 0;
    while (s[n]) n++;
    text(f, n * f->w < 240u ? (240u - n * f->w) >> 1 : 0, y, s, fg, bg);
}

static uint32_t slen(const char *p)
{
    uint32_t n = 0;
    while (p[n])
        n++;
    return n;
}

static void batt_icon(void)
{
    uint32_t w = batt_bar();
    uint32_t x = theme == THEME_AU_LIGHT ? 148u : 204u;
    uint32_t ink = theme == THEME_AU_LIGHT ? 0xFFFFu : C_TEXT;
    lcd_rect(x, 5, 23, 12, ink);
    lcd_rect(x + 23u, 8, 2, 6, ink);
    lcd_rect(x + 1u, 6, 21, 10, C_BAR);
    if (batt)
        lcd_rect(x + 2u, 7, w > 19u ? 19u : w, 8, w > 5u ? ink : C_RED);
}

static uint32_t g_fix;
static void local_time(char *out);
static uint32_t us_dst(void);
static uint32_t s_level(void);
static void draw_bars(uint32_t level)              /* four signal bars in the status bar */
{
    for (uint32_t i = 0; i < 4; i++)
        lcd_rect((theme == THEME_AU_LIGHT ? 124u : 180u) + i * 5u, 13 - i * 2u, 3, 4 + i * 2u, level > i * 3u ? (theme == THEME_AU_LIGHT ? 0xFFFFu : C_TEXT) : C_SEG);
}

static uint32_t bt_on, bt_link, nb_left;           /* Bluetooth setting / phone connected; message banner time */
static char bt_name[16];                           /* the module's name, as the page reports it */
static uint32_t text_hush;                         /* listen turns: a text is arriving, keep the speaker shut */
static void bt_route(uint32_t on);
static void bt_power(void);
__attribute__((unused)) static void bt_rename(void);
static void bt_check(void);
static void menu_draw(void);
static void on_key(uint32_t k);
static void sm_open(void);
static void fc_open(void);
static void ck_open(void);
static void ck_key(uint32_t k);
static void ck_draw(void);
static void ck_init(void);
static void ck_poll(void);
static void tl_open(void);
static void tl_key(uint32_t k);
static void hl_key(uint32_t k);
static void cw_key(uint32_t k);
static void rg2_key(uint32_t k);
static void hl_heard(uint32_t open);
static uint16_t hl_pk;
static uint32_t ck_ring;
static void sm_update(void);
static void sm_title(void);
static uint32_t sm_peak;
static void half_disc(uint32_t cx, uint32_t cy, uint32_t r, uint32_t color, uint32_t full);
/* The module's serial speed is not the cable's (the radio's lines came out as single junk bytes): find it.
   While a computer is linked and nothing sensible has come in, the speeds are tried in turn; two "?" or "S"
   lines from the computer at one speed settle it, kept until power-off. */
static const uint16_t bt_baud[10] = { 96, 48, 24, 192, 144, 384, 576, 288, 1152, 2304 };   /* hundreds of baud */
static uint32_t bt_bi, bt_ok, bt_wait, bt_good, cable_brr;
static void u1_speed(uint32_t brr)
{
    R32(0x40013800u) &= ~0x80u;                    /* anything still queued was for the old speed */
    u1q_r = u1q_w;
    for (uint32_t i = 0; i < 300000u && !(R32(0x4001381Cu) & 0x40u); i++)   /* let the last byte finish */
        ;
    R32(0x40013800u) &= ~1u;
    R32(0x4001380Cu) = brr;
    R32(0x40013800u) |= 1u;
}
static uint32_t bt_brr(void)                       /* the divider for the speed being tried */
{
    uint32_t r;
    return udiv(cable_brr * 1152u, bt_baud[bt_bi], &r);
}
static void bt_page_draw(void);
static void tn_page_draw(void);
static void tn_sub_key(uint32_t k);
static void of_open(void);
static void bt_rune(uint32_t x, uint32_t y, uint32_t sc, uint32_t color)   /* the Bluetooth mark, 7 x 13 times sc */
{
    static const uint8_t rune[13] = { 8, 12, 10, 73, 42, 28, 8, 28, 42, 73, 10, 12, 8 };
    for (uint32_t r = 0; r < 13u; r++)
        for (uint32_t c = 0; c < 7u; c++)
            if (rune[r] & (64u >> c))
                lcd_rect(x + c * sc, y + r * sc, sc, sc, color);
}
static void light_clock(void)
{
    char time[10];
    local_time(time);
    time[5] = 0;
    lcd_rect(180, 0, 60, 22, C_BAR);
    text(&F_S8, 192, 2, time[0] == '-' ? "--:--" : time, 0xFFFFu, C_BAR);
}

static void gps_status_pin(uint32_t x)
{
    static const uint8_t width[] = {4, 8, 10, 10, 10, 8, 6, 4, 2, 2};
    uint32_t ink = !gps_on ? C_BAR : g_fix ? C_GREEN : (theme == THEME_AU_LIGHT ? 0xFFFFu : C_DIM);
    for (uint32_t i = 0; i < sizeof width; i++)
        lcd_rect(x + 5u - width[i] / 2u, 5u + i, width[i], 1, ink);
    if (gps_on)
        lcd_rect(x + 3u, 8, 4, 3, C_BAR);
}

static void status_top(uint32_t level)          /* time left; percent, signal, battery right */
{
    char b[10];
    if (theme == THEME_AU_LIGHT) {
        lcd_rect(0, 0, WIDTH, 22, C_BAR);
        gps_status_pin(88);
        if (bt_on)
            bt_rune(105, 5, 1, bt_link ? 0x5DFFu : 0xAD55u);
        batt_icon();
        draw_bars(level);
        light_clock();
        return;
    }
    lcd_rect(144, 4, 9, 15, C_BAR);
    if (bt_on)
        bt_rune(145, 5, 1, bt_link ? C_BLUE : C_DIM);
    batt_icon();
    draw_bars(level);
    local_time(b);
    if (b[0] != '-') {                             /* 12-hour: "4:39 AM" */
        uint32_t h = (uint32_t)(b[0] - '0') * 10u + (uint32_t)(b[1] - '0'), r, h12;
        char t[9];
        udiv(h, 12, &h12);
        if (!h12) h12 = 12;
        t[0] = h12 > 9u ? '1' : ' ';
        t[1] = (char)('0' + udiv(h12, 10, &r) * 0u + r);
        t[2] = ':'; t[3] = b[3]; t[4] = b[4]; t[5] = ' ';
        t[6] = h < 12u ? 'A' : 'P'; t[7] = 'M'; t[8] = 0;
        lcd_rect(0, 0, 120, 22, C_BAR);
        text(&F_MED, 14, 0, t[0] == ' ' ? t + 1 : t, C_TEXT, C_BAR);
    }
}

static uint32_t pill(uint32_t x, const char *s, uint32_t c)
{
    uint32_t w = slen(s) * 11u + 14u;
    rcard(x, Y_CHIP, w, 28, c);
    text(&F_MED, x + 7u, Y_CHIP + 3u, s, theme == THEME_AU_LIGHT && c != C_GROUP ? 0xFFFFu : C_TEXT, c);
    return x + w + 6u;
}

static void draw_status(void)
{
    uint32_t x;
    if (in_menu || nb_left)
        return;
    status_top(mode == M_FM ? 0 : s_level());
    if (theme != THEME_AU_LIGHT)
        gps_status_pin(160);
    /* the pills inside the card: mode, squelch, scan / dual / side */
    lcd_rect(14, Y_CHIP, 214, 28, C_TILE);
    ln_clear(21);
    if (mode == M_FM)
        ln_str(0, "FM RADIO");
    else if (mode == M_CH) {
        ln_str(0, "CH");
        ln_num(3, CH(ch).num, 3, '0');
        ln[6] = 0;
    } else {
        ln_str(0, "VFO");
        ln[3] = 0;
    }
    x = pill(18, ln, C_BLUE);
    if (mode != M_FM) {
        ln_clear(5);
        if (mon) ln_str(0, "MON");
        else { ln_str(0, "SQ "); ln[3] = (char)('0' + sql); ln[4] = 0; }
        x = pill(x, ln, C_ORNG);
        x = pill(x, klock ? "LOCK" : scanning ? "SCAN" : rev ? "REV" : dual ? "DUAL" : ab ? "B" : "A",
                 klock ? C_RED : scanning ? C_GREEN : rev ? C_ORNG : dual ? C_GREEN : C_GROUP);
    }
}

/* The saved channel on (or within 1.25 kHz of) frequency f, plus one; 0 if none. GMRS beats FRS. */
static uint32_t chan_at(uint32_t f)
{
    uint32_t hit = 0, q = udiv(f, 125, &hit);
    hit = 0;
    for (uint32_t i = 0; i < NCHAN; i++) {
        if (chx_n && (!CHX_KEY[i] || ((CHX_KEY[i] - q + 1u) & 0xFFFu) > 2u))   /* empty, or not within one key: cannot be within 1.25 kHz */
            continue;
        uint32_t d = CH(i).f > f ? CH(i).f - f : f - CH(i).f;
        if (d < 125u && (!hit || CH(i).name[0] == 'G'))
            hit = i + 1u;
    }
    return hit;
}

static void name_put(uint32_t color)              /* ln, left in the card where the name goes */
{
    uint32_t n = 15;
    while (n && (ln[n - 1u] == ' ' || !ln[n - 1u])) n--;
    ln[n] = 0;
    lcd_rect(14, Y_NAME, 190, 36, C_TILE);
    if (n > 11u) {
        text(&F_MED, 18, Y_NAME + 5u, ln, color, C_TILE);
        return;
    }
    /* Scale the small alphabet to fit an 11-character memory name. */
    const Font *font = &F_S8;
    uint32_t fg = cx(color), bg = cx(C_TILE), shade[4];
    for (uint32_t a = 0; a < 4u; a++)
        shade[a] = (mix(fg >> 11, bg >> 11, a) << 11) |
                   (mix((fg >> 5) & 63u, (bg >> 5) & 63u, a) << 5) |
                   mix(fg & 31u, bg & 31u, a);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t glyph = (uint8_t)ln[i] - font->first;
        if (glyph >= font->count) glyph = ' ' - font->first;
        const uint8_t *bits = font->bits + glyph * font->stride;
        knob_poll();
        lcd_window(18u + 16u * i, Y_NAME, 16u, 34u);
        for (uint32_t y = 0; y < 34u; y++)
            for (uint32_t x = 0; x < 16u; x++) {
                uint32_t bit = (y >> 1) * 8u + (x >> 1);
                uint32_t pixel = shade[(bits[bit >> 2] >> (6u - 2u * (bit & 3u))) & 3u];
                wr_byte(pixel >> 8);
                wr_byte(pixel & 255u);
            }
        R32(GPIOC + BSRR) = LCD_CS;
    }
}

/* A short message where the name is; the name comes back after a second and a half. */
static void note(const char *s)
{
    if (in_menu)
        return;
    ln_clear(21);
    ln_str(0, s);
    name_put(C_ORNG);
    sq_note = 90;
}

static void draw_freq(void);

static void draw_name(void)
{
    if (in_menu)
        return;
    uint32_t color = C_TEXT;
    ln_clear(21);
    if (wx_alarm && !txing && !ptt) {
        ln_str(0, "WEATHER ALERT");
        color = C_RED;
    } else if (txing || ptt) {
        ln_str(0, txing ? "TX" : wx_ptt ? "Alert ended" : tx_spent ? "3 min limit" : "No TX here");      /* 12 letters fit on this line */
        if (txing) {
            uint32_t r, left = udiv((TX_LIMIT - (tx_scans < TX_LIMIT ? tx_scans : TX_LIMIT)) * 2u, 125, &r);   /* seconds to the 3 minute stop */
            ln_str(3, tx_lvl == 0 ? "low" : tx_lvl == 1 ? "mid" : "high");
            if (id_due)
                ln_str(0, "SAY ID ");
            ln_num(8, udiv(left, 60, &r), 1, ' ');      /* 8.0: the time left, m:ss */
            ln[9] = ':';
            ln_num(10, r, 2, '0');
        }
        color = C_RED;
    } else if (mode != M_CH) {
        draw_freq();
        return;
    } else if (nentry)
        ln_str(0, "Type frequency");
    else
        ln_str(0, CH(ch).name);
    name_put(color);
}

static const char *zone_name(uint32_t z);
static uint32_t ch_key(uint32_t i);

static void draw_freq(void)
{
    if (in_menu)
        return;
    if (theme == THEME_AU_LIGHT && mode == M_CH && !nentry) {
        uint32_t current_zone = zone ? zone : ch_key(ch) >> 12;
        if (current_zone) {
            lcd_rect(14, Y_FREQ, 190, 22, C_TILE);
            text(&F_MED, 18, Y_FREQ, zone_name(current_zone), C_DIM, C_TILE);
            return;
        }
    }
    uint32_t r, mhz, small = 0, want = mode == M_FM ? (ent_lead >= 8u ? 3u : 4u) : 6u;
    ln_clear(9);
    if (nentry) {
        /* digits typed so far, then dashes */
        uint32_t v = entry;
        char d[6];
        for (uint32_t i = nentry; i--;) {
            v = udiv(v, 10, &r);
            d[i] = (char)('0' + r);
        }
        for (uint32_t i = 0; i < want; i++) {
            uint32_t at = mode != M_FM ? (i < 3 ? i : i + 1) : want == 3u ? (i < 2 ? i + 2 : 5) : (i < 3 ? i + 1 : 5);
            ln[at] = i < nentry ? d[i] : '-';
        }
        ln[mode == M_FM ? 4 : 3] = '.';
    } else if (mode == M_FM) {
        mhz = udiv(fm, 10, &r);
        ln_num(1, mhz, 3, ' ');
        ln[4] = '.';
        ln[5] = (char)('0' + r);
    } else {
        mhz = udiv(rxf(), 100000, &r);              /* with reverse on: the input, where it listens */
        if (mhz >= 1000u) {                        /* Wide RX above 1 GHz: 1296.200 */
            ln_num(0, mhz, 4, ' ');
            ln[4] = '.';
            ln_num(5, udiv(r, 100, &small), 3, '0');
        } else {
            ln_num(0, mhz, 3, ' ');
            ln[3] = '.';
            ln_num(4, udiv(r, 10, &small), 4, '0');
        }
    }
    if (mode != M_CH) {
        if (!wx_alarm && !txing && !ptt && !sq_note) {
            name_put(nentry ? C_ACCENT : C_TEXT);
            text(&F_S8, 167, Y_NAME + 13u, "MHz", C_DIM, C_TILE);
        }
        ln_clear(21);
        uint32_t ink = C_DIM;
        if (mode == M_FM && fmw_open) {
            uint32_t c = other.mode == M_CH ? other.ch + 1u : chan_at(other.freq);
            ln_str(0, ab ? "A: " : "B: ");
            ln_str(3, c ? CH(c - 1u).name : "VFO");
            ink = C_GREEN;
        } else if (mode == M_FM)
            ln_str(0, "FM Radio");
        else {
            uint32_t c = chan_at(freq);
            if (rp_f && rp_f == freq)
                ln_str(0, rp_name);
            else if (c)
                ln_str(0, CH(c - 1u).name);
            else {
                ln_str(0, "VFO ");
                ln_str(4, step_name[step_i]);
            }
        }
        lcd_rect(14, Y_FREQ, 190, 22, C_TILE);
        text(&F_S8, 18, Y_FREQ, ln, ink, C_TILE);
        return;
    }
    lcd_rect(14, Y_FREQ, 190, 22, C_TILE);
    ln_str(9, "MHz");
    ln[12] = 0;
    text(&F_S8, 18, Y_FREQ, ln, nentry ? C_ACCENT : C_DIM, C_TILE);
}

static void of_short(uint32_t at, int32_t s)       /* "+0.6", "+0.15", "-5.0", "+12.5" into ln (5 places) */
{
    uint32_t r, a = (uint32_t)(s < 0 ? -s : s), m = udiv(a, 100000, &r), d1 = udiv(r, 10000, &r), d2 = udiv(r, 1000, &r);
    ln[at++] = s < 0 ? '-' : '+';
    if (m >= 10u) {
        ln_num(at, m, 2, '0');
        at += 2;
    } else
        ln[at++] = (char)('0' + m);
    ln[at++] = '.';
    ln[at++] = (char)('0' + d1);
    if (d2 && m < 10u)
        ln[at] = (char)('0' + d2);
}

static void draw_info(void)
{
    if (in_menu)
        return;
    ln_clear(21);
    if (mode != M_FM) {
        ln_str(0, dmr_on ? "DMR" : is_am() ? "AM" : RXM == 2u ? "NFM" : RXM == 4u ? "USB" : "FM");
        if (mode == M_CH && sk_get(ch) && !ch_shift(ch))
            ln_str(3, "skip");
        if (mode == M_CH) {
            const Chan *c = &CH(ch);
            int32_t sh = ch_shift(ch);
            if (sh)                                 /* repeater shift in MHz */
                of_short(3, sh);
            if (tx_tone()) {                        /* T: the channel's tone, A: the one heard (auto) */
                uint32_t r, hz = udiv(tone_regs[tx_tone() - 1u][0], 10, &r);
                ln[8] = c->tone ? 'T' : 'A';
                ln_num(9, hz, 3, ' ');
                ln[12] = '.';
                ln[13] = (char)('0' + r);
            } else if (c->flags & CH_DCS)
            {
                ln[8] = 'D';
                ln[9] = (char)('0' + ((c->dcs >> 6) & 7u));
                ln[10] = (char)('0' + ((c->dcs >> 3) & 7u));
                ln[11] = (char)('0' + (c->dcs & 7u));
            }
            else if (c->flags & CH_NOTX)
                ln_str(8, "listen only");
            else if (ad_code && ad_f == freq) {
                ln[8] = 'A'; ln[9] = 'D';
                ln[10] = (char)('0' + ((ad_code >> 6) & 7u));
                ln[11] = (char)('0' + ((ad_code >> 3) & 7u));
                ln[12] = (char)('0' + (ad_code & 7u));
            }
        } else {
            int32_t sh = vfo_shift();
            if (sh)                                 /* the offset in MHz, as for channels */
                of_short(3, sh);
            else
                ln_str(4, freq < 30000000u ? "VHF" : "UHF");
            if (tx_tone()) {
                uint32_t r, hz = udiv(tone_regs[tx_tone() - 1u][0], 10, &r);
                ln[8] = cur_tone() ? 'T' : 'A';
                ln_num(9, hz, 3, ' ');
                ln[12] = '.';
                ln[13] = (char)('0' + r);
            } else if (cur_dcs()) {
                ln[8] = 'D';
                ln[9] = (char)('0' + ((cur_dcs() >> 6) & 7u));
                ln[10] = (char)('0' + ((cur_dcs() >> 3) & 7u));
                ln[11] = (char)('0' + (cur_dcs() & 7u));
            } else if (ad_code && ad_f == freq) {
                ln[8] = 'A'; ln[9] = 'D';
                ln[10] = (char)('0' + ((ad_code >> 6) & 7u));
                ln[11] = (char)('0' + ((ad_code >> 3) & 7u));
                ln[12] = (char)('0' + (ad_code & 7u));
            }
        }
        if (rx_tone() || rx_dcs())
            ln_str(15, "TSQ");

    }
    {
        uint32_t n = 21;
        while (n && (ln[n - 1u] == ' ' || !ln[n - 1u])) n--;
        ln[n] = 0;
        if (n > 18u) ln[n = 18u] = 0;
        lcd_rect(72, Y_INFO, 154, 17, C_TILE);
        text(&F_S8, 222u - n * 8u, Y_INFO, ln, C_DIM, C_TILE);
    }
}

/* S-meter. Signal reading to dBm is reading / 2 - 160 (the chip family's rule, not yet checked
   against a signal generator on this radio). S9 = -93 dBm, 6 dB per S-unit below it, then +10 dB steps:
   level 0-9 = S0-S9, 10-13 = S9+10 ... S9+40. */
static uint32_t s_of(uint32_t v)
{
    uint32_t r, k;
    if (v < 38u)
        return 0;
    if (v < 134u)
        return udiv(v - 26u, 12, &r);
    k = udiv(v - 134u, 20, &r);
    return 9u + (k > 4u ? 4u : k);
}

static uint32_t s_level(void)
{
    if (sq_fac && !is_open && !mon && sql && mode != M_FM)   /* factory squelch: noise is not shown as a signal */
        return 0;
    return s_of(rssi);
}

static uint32_t fm_level(void)                    /* 8.2: FM radio bars from the FM chip's own signal reading */
{
    static uint8_t n, lv;
    if (!(n++ & 31u)) {
        uint32_t v = (fm_read(0x0B) >> 9) & 0x7Fu, r;
        lv = (uint8_t)(v < 12u ? 0u : v >= 60u ? 12u : udiv(v - 12u, 4, &r));
    }
    return lv;
}
static void draw_meter(uint32_t force)
{
    uint32_t level;
    if (in_menu)
        return;
    level = mode == M_FM && !fmw_open ? fm_level() : s_level();
    if (level != meter_level || force) {
        meter_level = level;
        for (uint32_t i = 0; i < 12; i++)
        {
            uint32_t c = i >= level ? C_SEG : i < 8u ? C_GREEN : i < 11u ? C_ORNG : C_RED, x = 18u + i * 17u;
            lcd_rect(x + 1u, Y_METER, 12, 14, c);
            lcd_rect(x, Y_METER + 1u, 14, 12, c);
        }
        draw_bars(level);
    }
}

static void draw_meter_text(void)                 /* "S9+20" at the card's bottom left */
{
    uint32_t lv;
    if (in_menu)
        return;
    lcd_rect(16, Y_INFO, 56, 17, C_TILE);
    if (mode == M_FM)
        return;
    lv = s_level();
    ln_clear(6);
    ln[0] = 'S';
    ln[1] = (char)('0' + (lv > 9u ? 9u : lv));
    if (lv > 9u) {
        ln[2] = '+';
        ln_num(3, (lv - 9u) * 10u, 2, '0');
    }
    ln[5] = 0;
    text(&F_S8, 18, Y_INFO, ln, C_DIM, C_TILE);
}

static void draw_rx(void)
{
    if (in_menu)
        return;
    uint32_t c = txing ? C_RED : (mode == M_FM || is_open) ? C_GREEN : C_TILE;   /* a dot by the name */
    if (nb_left)
        return;
    lcd_rect(210, Y_FREQ + 7u, 12, 8, c);
    lcd_rect(212, Y_FREQ + 5u, 8, 12, c);
}

/* The other side, small, at the bottom: "B 146.520 2M CALL". */
static void draw_other(void)
{
    uint32_t r, f = other.mode == M_CH ? CH(other.ch).f : other.freq, mhz;
    if (in_menu)
        return;
    rcard(6, 204, 228, 72, C_TILE);
    text(&F_S8, 18, 209, ab ? "SIDE A" : "SIDE B", C_DIM, C_TILE);
    ln_clear(21);
    mhz = udiv(f, 100000, &r);
    ln_num(0, mhz, 3, ' ');
    ln[3] = '.';
    ln_num(4, udiv(r, 100, &r), 3, '0');
    ln_str(9, other.mode == M_CH ? CH(other.ch).name : "VFO");
    ln[18] = 0;
    text(&F_MED, 18, 227, ln, C_TEXT, C_TILE);
    text(&F_S8, 18, 252, other.mode == M_CH && CH(other.ch).tone ? "FM  TONE" : "FM", C_DIM, C_TILE);
}

static void draw_gps_home(void);
static void draw_all(void)
{
    draw_gps_home();
    draw_other();
    draw_name();
    draw_status();
    draw_freq();
    draw_info();
    draw_meter(1);
    draw_meter_text();
    draw_rx();
}

/* ---- actions --------------------------------------------------------------------------------- */
static void rp_match(void);
static void retune(void)
{
    rev = 0;
    if (mode == M_FM) {
        R32(GPIOC + BRR) = SPK;
        fm_tune();
    } else {
        ch_mp = 0;
        if (mode == M_CH) {
            freq = CH(ch).f;
            ch_mp = CH(ch).mp;
        } else
            rp_match();                            /* VFO: a repeater of the list here? its shift, tone and call */
        rf_tune();
    }
    draw_freq();
    draw_name();
    draw_info();
}

/* 1: a scan does not stop on channel i: marked "skip" in the list or on the radio, or outside the group chosen
   in Settings > Scan (All, Ham = 2 m and 70 cm, GMRS = 462/467 MHz, Air = 108-137 MHz, Other = the rest). */
static uint32_t scan_pass(uint32_t i)
{
    uint32_t f = CH(i).f;
    uint32_t ham = (f >= 14400000u && f <= 14800000u) || (f >= 22200000u && f <= 22500000u) || (f >= 42000000u && f <= 45000000u);
    uint32_t gm = f >= 46200000u && f <= 46800000u, air = f >= 10800000u && f < 13700000u;
    if ((CH(i).flags & CH_SKIP) || sk_get(i))
        return 1;
    return scan_grp == 1u ? !ham : scan_grp == 2u ? !gm : scan_grp == 3u ? !air : scan_grp == 4u ? ham || gm || air : 0;
}

static uint32_t ch_key(uint32_t i)                  /* 0: an empty place; else the zone is in the top four bits */
{
    return chx_n ? CHX_KEY[i] : 1u | ((uint32_t)chtab()->c[i].zone << 12);
}
static uint32_t ch_hide(uint32_t i)                 /* 1: an empty place, or a channel outside the chosen zone */
{
    uint32_t k = ch_key(i);
    return !k || (zone && (k >> 12) != zone);
}
/* Zones (8.5): every channel can belong to one of 15. With a zone chosen, Up, Down and the scan stay inside it.
   Their names come from wavexradio.com/channels ("WXZN", then 15 names of 12 bytes, at ZON_BASE). */
#define ZON_BASE 0x1F8000u
static const char *zone_name(uint32_t z)
{
    char *t = xr(ZON_BASE, 4, 0);
    uint32_t named = t[0] == 'W' && t[1] == 'X' && t[2] == 'Z' && t[3] == 'N';
    if (!z)
        return "All channels";
    t = xr(ZON_BASE + 4u + (z - 1u) * 12u, 12, 0);
    t[11] = 0;
    if (!named || !t[0] || t[0] == (char)0xFF) {
        t[0] = 'Z'; t[1] = 'o'; t[2] = 'n'; t[3] = 'e'; t[4] = ' ';
        t[5] = (char)(z > 9u ? '1' : '0' + z);
        t[6] = (char)(z > 9u ? '0' + z - 10u : 0);
        t[7] = 0;
    }
    return t;
}
static void zone_set(uint32_t up)                   /* the next (or the one before) zone that has channels in it */
{
    uint32_t z = zone, tries = 16, i;
    do {
        z = up ? (z < 15u ? z + 1u : 0) : (z ? z - 1u : 15u);
        for (i = 0; z && i < NCHAN; i++)
            if ((ch_key(i) >> 12) == z)
                break;
    } while (z && i >= NCHAN && --tries);
    zone = (uint8_t)z;
}
static void on_key(uint32_t k);
static void apps_launch(uint32_t i);
static void rev_toggle(void);
/* What a key can be given to do (8.5, Studio): 1 to 63 an app (as apps_launch numbers them), 40 hex + a key: as if
   that key were pressed, 80 lock, 81 reverse, 82 offset screen, 83 monitor, 84 next zone, 86 transmit power. */
static void side_act(uint32_t a)
{
    if (a < 0x40u)
        apps_launch(a);
    else if (a < 0x80u)
        on_key(a & 0x3Fu);
    else if (a == 0x80u) {
        klock ^= 1u;
        draw_status();
        note(klock ? "Keys locked" : "Keys unlocked");
    } else if (a == 0x81u)
        rev_toggle();
    else if (a == 0x82u)
        of_open();
    else if (a == 0x83u) {
        mon ^= 1u;
        draw_status();
    } else if (a == 0x84u)
        zone_step();
    else if (a == 0x86u) {                         /* 8.5: transmit power, Low > Mid > High */
        txp = txp < 2u ? txp + 1u : 0;
        note(txp == 0 ? "TX power Low" : txp == 1 ? "TX power Mid" : "TX power High");
    } else
        cm_open();
}
static void bump(uint32_t up)
{
    entry = nentry = 0;
    if (mode == M_CH) {
        uint32_t tries = NCHAN;
        do
            ch = up ? (ch + 1 < NCHAN ? ch + 1 : 0) : (ch ? ch - 1 : NCHAN - 1);
        while ((ch_hide(ch) || (scanning && scan_pass(ch))) && --tries);   /* over empty places and other zones; a scan also over skips and other groups */
    }
    else if (mode == M_VFO) {
        uint32_t s = rxm == 4u ? 10u : steps[step_i], lo = wide_rx ? 1400000u : 10000000u, top = wide_rx ? 185000000u : 60000000u;
        if (up) {
            freq = freq + s < top ? freq + s : lo;
            if (freq >= 66000000u && freq < 89400000u)      /* Wide RX: the chip has no 660-840 MHz; 840-894 is cell phones */
                freq = 89400000u;
        } else {
            freq = freq >= lo + s ? freq - s : top - s;
            if (freq >= 66000000u && freq < 89400000u)
                freq = 66000000u - s;
        }
    } else {
        if (up)
            fm = fm < 1080u ? fm + 1 : 875u;
        else
            fm = fm > 875u ? fm - 1 : 1080u;
    }
}

static void move(uint32_t up)
{
    bump(up);
    retune();
    if (mode == M_CH)
        draw_status();
}
static void zone_step(void)                         /* 8.5: on to the next zone, and say which */
{
    zone_set(1);
    if (mode == M_CH && ch_hide(ch))
        move(1);
    note(zone_name(zone));
}

static void set_mode(uint32_t m)
{
    entry = nentry = 0;
    scanning = 0;
    rev = 0;
    if (mode == M_FM)
        fm_off();
    mode = m;
    if (m == M_FM)
        fm_on();
    else {
        if (m == M_CH)
            freq = CH(ch).f;
        rf_tune();
    }
    draw_all();
}

/* ---- saved settings ---------------------------------------------------------------------------
   Kept in the last 1 KB page of the processor's own flash (0x0801FC00), far from the loader (first
   4 KB, write-protected) and beyond anything the loader stores. Records of 16 half-words are added
   one after another; the page is erased only when all 32 places are used. The register sequence
   is the loader's own (its routines 0x080004A0 erase, 0x08000544 program). */
#define SET_PAGE  0x0801FC00u
#define SET_WORDS 16u
#define SET_SLOTS 32u
#define SET_MAGIC 0x5533u
#define FL_ACR  R32(0x40022000u)
#define FL_KEYR R32(0x40022004u)
#define FL_SR   R32(0x4002200Cu)
#define FL_CR   R32(0x40022010u)
#define FL_AR   R32(0x40022014u)
static uint16_t set_saved[SET_WORDS], set_seen[SET_WORDS];
static uint32_t set_slot, set_quiet, set_writes;

static void set_pack(uint16_t *w)
{
    uint32_t sum = 0, m = mode == M_FM ? before_fm : mode;
    w[0] = SET_MAGIC;
    w[1] = (uint16_t)(sql | (step_i << 4) | (theme << 8) | (ab << 12) | ((vrx >> 5) << 13));
    w[2] = (uint16_t)(m | (other.mode << 4) | (cid << 8) | (dual << 9) | (roger << 10) | (big_text << 12) | (gps_keep << 13) | (txp << 14));
    w[3] = (uint16_t)(ch | ((uint32_t)ap_fi << 12) | ((uint32_t)(tx_off && !RX_LOCK) << 15));   /* 8.5: only a TX off chosen in Settings is kept: a listen-only build no longer leaves TX off for the next build */
    w[4] = (uint16_t)((other.ch & 0xFFu) | (busy_lock << 8) | (tail_on << 9) | (vox_lv << 10) | (at_off << 13) | (wide_rx << 14) | ((rxm >> 2) << 15));
    w[5] = (uint16_t)(fm | ((vrx & 31u) << 11));   /* 7.5e: the receive code rides in the spare bits */
    w[6] = (uint16_t)freq;
    w[7] = (uint16_t)((freq >> 16) | ((uint32_t)zone << 12));
    w[8] = (uint16_t)other.freq;
    w[9] = (uint16_t)((other.freq >> 16) | ((other.ch >> 8) << 12) | ((prio >> 8) << 14));
    w[10] = (uint16_t)(tz12 | ((fmw_off ^ 1u) << 5) | ((rxm & 3u) << 6) | ((saver_off ^ 1u) << 8) | (scan_grp << 9) | (wx_on << 12) | (sq_fac << 13) | (burst << 15));
    w[11] = (uint16_t)((prio & 0xFFu) | (ap_ssid << 8) | (ap_iv << 12));
    w[13] = (uint16_t)ap_call;
    w[14] = (uint16_t)(ap_call >> 16);
    w[12] = (uint16_t)(vtone | (tsq << 8) | (bl_i << 9) | (no_speak << 11) | (bt_on << 12) | ((uint32_t)aud_lv << 13));
    for (uint32_t i = 0; i < 15; i++)
        sum += w[i];
    w[15] = (uint16_t)(sum ^ 0xA5A5u);
}

static const uint16_t *set_at(uint32_t slot)
{
    return (const uint16_t *)(SET_PAGE + slot * SET_WORDS * 2u);
}

static uint32_t set_valid(const uint16_t *w)
{
    uint32_t sum = 0;
    if (w[0] != SET_MAGIC)
        return 0;
    for (uint32_t i = 0; i < 15; i++)
        sum += w[i];
    return w[15] == (uint16_t)(sum ^ 0xA5A5u);
}

static uint32_t set_blank(const uint16_t *w)
{
    for (uint32_t i = 0; i < SET_WORDS; i++)
        if (w[i] != 0xFFFFu)
            return 0;
    return 1;
}

/* At start-up: take the newest good record, checking every value before using it. */
static void set_load(void)
{
    const uint16_t *w = 0;
    uint32_t f, of;
    set_slot = 0;
    for (uint32_t i = 0; i < SET_SLOTS; i++) {
        if (set_valid(set_at(i)))
            w = set_at(i);
        if (!set_blank(set_at(i)))
            set_slot = i + 1;                     /* first place after everything written so far */
    }
    if (!w)
        return;
    f = w[6] | ((uint32_t)(w[7] & 0xFFFu) << 16);
    of = w[8] | ((uint32_t)(w[9] & 0xFFFu) << 16);
    zone = (uint8_t)(w[7] >> 12);
    if ((w[1] & 15u) <= 9u) sql = w[1] & 15u;
    if (((w[1] >> 4) & 15u) < NSTEPS) step_i = (w[1] >> 4) & 15u;
    uint32_t saved_theme = (w[1] >> 8) & 15u;
    if (saved_theme < NTHEME && (saved_theme != 5u || (stu_fl & 1u)))
        theme = saved_theme;
    ab = (w[1] >> 12) & 1u;
    cid = (w[2] >> 8) & 1u;
    burst = (w[10] >> 15) & 1u;
    dual = (w[2] >> 9) & 1u;
    roger = (w[2] >> 10) & 3u;                     /* 7.4; earlier records have 0 here: off */
    if (roger > 2u)
        roger = 0;
    big_text = (w[2] >> 12) & 1u;
    gps_keep = (w[2] >> 13) & 1u;
    if ((w[2] >> 14) <= 2u) txp = w[2] >> 14;
    if ((w[10] & 31u) <= 26u) tz12 = w[10] & 31u;
    rxm = (w[10] >> 6) & 3u;
    fmw_off = ((w[10] >> 5) & 1u) ^ 1u;            /* 8.5: the bit now means On, so FM watch starts Off (FM sounds cleaner) */
    saver_off = !((w[10] >> 8) & 1u);              /* the bit means "on" (7.2): off after 7.1 and on a fresh radio */
    if (((w[10] >> 9) & 7u) <= 4u) scan_grp = (w[10] >> 9) & 7u;
    wx_on = (w[10] >> 12) & 1u;
    sq_fac = (w[10] >> 13) & 1u;
    if (((w[11] & 0xFFu) | ((w[9] >> 14) << 8)) <= NCHAN) prio = (w[11] & 0xFFu) | ((w[9] >> 14) << 8);
    ap_ssid = (w[11] >> 8) & 15u;
    if ((w[11] >> 12) <= 5u) ap_iv = w[11] >> 12;
    if (w[13] != 0xFFFFu || w[14] != 0xFFFFu) ap_call = w[13] | (uint32_t)w[14] << 16;
    if (ap_call >= 2565726409u) ap_call = 0;
    if ((w[12] & 0xFFu) <= 50u + NDCS && (w[12] >> 15) == 0) {
        aud_lv = (uint8_t)((w[12] >> 13) & 3u);
        no_speak = (w[12] >> 11) & 1u;
        bt_on = (w[12] >> 12) & 1u;
        vtone = w[12] & 0xFFu;
        tsq = (w[12] >> 8) & 1u;
        bl_i = (w[12] >> 9) & 3u;
    }
    if ((w[3] & 0xFFFu) < NCHAN) ch = w[3] & 0xFFFu;
    ap_fi = (uint8_t)((w[3] >> 12) & 7u);
    tx_off = (uint8_t)((w[3] >> 15) | RX_LOCK);
    if (((w[4] & 0xFFu) | (((w[9] >> 12) & 3u) << 8)) < NCHAN) other.ch = (w[4] & 0xFFu) | (((w[9] >> 12) & 3u) << 8);
    busy_lock = (w[4] >> 8) & 1u;
    tail_on = (w[4] >> 9) & 1u;
    at_off = (w[4] >> 13) & 1u;
    wide_rx = (w[4] >> 14) & 1u;
    if (w[4] >> 15) rxm = 4;                       /* USB: the third bit of rxm */
    vox_lv = (w[4] >> 10) & 7u;
    if (vox_lv > 5u)
        vox_lv = 0;
    if ((w[5] & 0x7FFu) >= 875u && (w[5] & 0x7FFu) <= 1080u) fm = w[5] & 0x7FFu;
    vrx = (w[5] >> 11) | (((w[1] >> 13) & 7u) << 5);
    if (vrx > 50u + NDCS)
        vrx = 0;
    if (f >= 1400000u && f < 185000000u) freq = f;
    if (of >= 1400000u && of < 185000000u) other.freq = of;
    mode = (w[2] & 3u) == M_VFO ? M_VFO : M_CH;
    other.mode = ((w[2] >> 4) & 3u) == M_VFO ? M_VFO : M_CH;
    if (mode == M_CH)
        freq = CH(ch).f;
    for (uint32_t i = 0; i < SET_WORDS; i++)
        set_saved[i] = w[i];
}

static uint32_t fl_wait(void)                      /* 1 = finished without an error flag */
{
    for (uint32_t i = 0; i < 0xB0000u; i++) {
        uint32_t st = FL_SR;
        if (!(st & 1u))
            return (st & 0x14u) ? 0 : 1;
    }
    return 0;
}

/* Write the current settings as a new record. Touches nothing outside the settings page. */
static void set_save(void)
{
    uint16_t w[SET_WORDS];
    uint32_t acr, ok = 1;
    volatile uint16_t *p;
    __asm__ volatile("cpsid i");                  /* no interrupt while the flash is being written */
    set_pack(w);
    acr = FL_ACR;
    FL_ACR = acr & ~0x10u;                        /* as the loader does: no prefetch while flash is written */
    __asm__ volatile("isb");
    if (FL_CR & 0x80u) {
        FL_KEYR = 0x45670123u;
        FL_KEYR = 0xCDEF89ABu;
    }
    FL_SR = 0x35u;
    if (set_slot >= SET_SLOTS || !set_blank(set_at(set_slot))) {     /* page full: erase it */
        ok = fl_wait();
        if (ok) {
            FL_CR |= 2u;
            FL_AR = SET_PAGE;
            FL_CR |= 0x40u;
            ok = fl_wait();
            FL_CR &= ~2u;
        }
        set_slot = 0;
    }
    p = (volatile uint16_t *)(SET_PAGE + set_slot * SET_WORDS * 2u);
    for (uint32_t i = 0; ok && i < SET_WORDS; i++) {
        if (w[i] == 0xFFFFu)
            continue;                              /* already what an erased place holds */
        ok = fl_wait();
        if (!ok)
            break;
        FL_CR |= 1u;
        p[i] = w[i];
        ok = fl_wait();
        FL_CR &= ~1u;
    }
    FL_CR |= 0x80u;                               /* locked again */
    FL_ACR = acr;
    set_slot++;
    set_writes++;
    for (uint32_t i = 0; i < SET_WORDS; i++)      /* whatever happened, do not retry the same values in a loop */
        set_saved[i] = w[i];
    if (gps_on || bt_link)
        __asm__ volatile("cpsie i");
}

/* Called once a second: save when something has changed and then stayed the same for five seconds. */
static void set_tick(void)
{
    uint16_t w[SET_WORDS];
    uint32_t same_as_saved = 1, same_as_seen = 1;
    set_pack(w);
    for (uint32_t i = 0; i < SET_WORDS; i++) {
        if (w[i] != set_saved[i]) same_as_saved = 0;
        if (w[i] != set_seen[i]) same_as_seen = 0;
        set_seen[i] = w[i];
    }
    if (same_as_saved || !same_as_seen || scanning) {
        set_quiet = 0;
        return;
    }
    if (++set_quiet >= 2u) {                       /* 8.5: two quiet seconds (was five): the power switch cuts the
                                                      battery at once, so a channel picked just before was lost */
        set_quiet = 0;
        set_save();
    }
}
/* 8.5: write the settings now if they differ from what is in flash (leaving Settings). Thanks to lalcaraz. */
static void set_flush(void)
{
    uint16_t w[SET_WORDS];
    set_pack(w);
    for (uint32_t i = 0; i < SET_WORDS; i++)
        if (w[i] != set_saved[i]) {
            set_save();
            set_quiet = 0;
            return;
        }
}

static void ab_switch(void);
/* ---- tools: signal hunter and spectrum ----------------------------------------------------------- */
enum { SCR_HOME, SCR_MENU, SCR_HUNT, SCR_SPEC, SCR_APPS, SCR_GPS, SCR_RANGE, SCR_FLAP, SCR_WPT, SCR_SNAKE, SCR_TEXT, SCR_TET, SCR_DTMF, SCR_PAC, SCR_SAT, SCR_APRS, SCR_SMTR, SCR_OFFS, SCR_RPT, SCR_HW, SCR_FC, SCR_CLK, SCR_TOOLS, SCR_LOG, SCR_CW, SCR_REG, SCR_CHK, SCR_CHM, SCR_PAGER };   /* values of in_menu: which screen is up */
static void set_mode(uint32_t m);
static void home_draw(void);
static void move(uint32_t up);
static uint16_t hunt_peak;
static uint8_t hunt_div;
#define SP_BINS 110u
#define SP_X    10u
#define SP_TOP  96u
#define SP_H    72u
#define WF_Y    (SP_TOP + SP_H + 10u)
#define WF_H    48u
static uint32_t sp_center, sp_best, sp_best_f, sp_peak, sp_peak_rssi, sp_home;
static uint8_t sp_i, sp_wait, sp_step, sp_sonde;

static void tool_bar(const char *title)
{
    lcd_clear();
    lcd_rect(0, 0, WIDTH, 28, C_BAR);
    lcd_rect(0, 28, WIDTH, 1, C_SEG);
    text_c(&F_MED, 3, title, theme == THEME_AU_LIGHT ? 0xFFFFu : C_TEXT, C_BAR);
}

/* "146.520 MHz" at the given place */
static void freq_line(uint32_t f, uint32_t y, uint32_t color)
{
    uint32_t r, mhz = udiv(f, 100000, &r);
    ln_clear(16);
    ln_num(0, mhz, 3, ' ');
    ln[3] = '.';
    ln_num(4, udiv(r, 10, &r), 4, '0');
    ln_str(9, "MHz");
    text(&F_MED, 10, y, ln, color, C_BG);
}

static void dbm_text(uint32_t at, uint32_t level)        /* "-103 dBm" into ln */
{
    uint32_t half = level >> 1;
    if (half < 160u) {
        ln[at] = '-';
        ln_num(at + 1, 160u - half, 3, ' ');
    } else
        ln_num(at + 1, half - 160u, 3, ' ');
    ln_str(at + 5, "dBm");
}

static void hunt_static(void)
{
    tool_bar("SIGNAL HUNTER");
    freq_line(freq, 40, C_CYAN);
    hint(10, 296, "up/down tune  OK reset peak");
}

static void hunt_open(void)
{
    if (mode == M_FM)
        set_mode(before_fm);
    in_menu = SCR_HUNT;
    hunt_peak = 0;
    hunt_div = 0;
    hunt_static();
}

/* Called after every signal reading (20 ms); redraws five times a second. */
static void hunt_update(void)
{
    uint32_t w, p, half;
    if (rssi > hunt_peak)
        hunt_peak = rssi;
    if (++hunt_div < 10u)
        return;
    hunt_div = 0;
    half = rssi >> 1;                              /* the big number: dBm without its minus sign */
    ln_clear(7);
    ln[1] = half < 160u ? '-' : ' ';
    ln_num(2, half < 160u ? 160u - half : half - 160u, 3, ' ');
    text(&F_BIG, 22, 76, ln, C_ACCENT, C_BG);
    text(&F_MED, 180, 104, "dBm", C_DIM, C_BG);
    w = rssi > 40u ? rssi - 40u : 0;               /* bar: 40 .. 260 across 220 pixels */
    if (w > 220u) w = 220u;
    p = hunt_peak > 40u ? hunt_peak - 40u : 0;
    if (p > 219u) p = 219u;
    lcd_rect(10, 150, w, 44, w > 130u ? C_RED : C_GREEN);
    lcd_rect(10 + w, 150, 220u - w, 44, C_SEG);
    lcd_rect(10, 146, 222, 4, C_BG);               /* clear where an earlier peak mark stuck out */
    lcd_rect(10, 194, 222, 4, C_BG);
    lcd_rect(10 + p, 146, 2, 52, C_TEXT);          /* peak mark */
    ln_clear(20);
    ln_str(0, "Peak");
    dbm_text(5, hunt_peak);
    text(&F_MED, 10, 210, ln, C_TEXT, C_BG);
}

static void rf_hop(uint32_t f)                     /* quick retune for the sweep: frequency only */
{
    rf_write(0x30, 0x0000);
    rf_freq(f);
    if (!cp4819)
        rf_write(0x30, 0x0200);
    rf_write(0x30, 0xBFF1);
    R32(GPIOC + BRR) = RX_A | RX_B | TX_A | TX_B;
    R32(GPIOC + BSRR) = f < 30000000u ? RX_A : RX_B;
}

static uint32_t sp_freq(uint32_t i)
{
    return sp_center + i * steps[sp_step] - (SP_BINS / 2u) * steps[sp_step];
}

static void spec_static(void)
{
    tool_bar(sp_sonde ? "BALLOON FINDER" : "SPECTRUM");
    freq_line(sp_center, 34, C_CYAN);
    ln_clear(24);
    ln_str(0, sp_step == 0 ? "5 kHz" : sp_step == 1 ? "12.5 kHz" : "25 kHz");
    ln_str(9, "per bar");
    text(&F_SML, 10, 60, ln, C_DIM, C_BG);
    lcd_rect(SP_X + SP_BINS, SP_TOP + SP_H + 2, 1, 6, C_TEXT);      /* centre mark */
    hint(10, 278, "up/down: move  P1 P2: width");
    hint(10, 296, "OK: tune to peak  back: exit");
    sp_i = 0;
    sp_wait = 0;
    sp_best = 0;
    rf_hop(sp_freq(0));
}

/* sonde = 1: the weather-balloon band, centred on 403 MHz with 25 kHz bars (401.6 to 404.4 MHz;
   up/down moves through the rest of 400-406). */
static void spec_open(uint32_t sonde)
{
    if (mode == M_FM)
        set_mode(before_fm);
    scanning = 0;
    if (is_open)
        squelch(0);                                /* silent while sweeping */
    in_menu = SCR_SPEC;
    sp_home = freq;
    sp_sonde = sonde;
    sp_center = sonde ? 40300000u : freq;
    sp_step = sonde ? 3u : step_i;
    sp_peak = 0;
    spec_static();
}

/* Called every 2 ms: one bar every 8 ms, 110 bars a sweep. */
static void spec_step(void)
{
    uint32_t r, h;
    if (++sp_wait < 4u)
        return;
    sp_wait = 0;
    r = rf_read(0x67) & 0x1FFu;
    h = r > 50u ? (r - 50u) >> 2 : 0;
    if (h > SP_H) h = SP_H;
    lcd_rect(SP_X + sp_i * 2u, SP_TOP, 2, SP_H - h, C_BG);
    lcd_rect(SP_X + sp_i * 2u, SP_TOP + SP_H - h, 2, h, h > 36u ? C_RED : C_ACCENT);
    {                                              /* the waterfall (8.1): one row a sweep, dark blue to red */
        uint32_t v = r > 60u ? r - 60u : 0, c;
        if (v > 127u) v = 127u;
        c = v < 32u ? v : v < 64u ? (((v - 32u) * 2u) << 5) | 31u : v < 96u ? ((v - 64u) << 11) | (63u << 5) | (31u - (v - 64u))
          : (31u << 11) | ((63u - (v - 96u) * 2u) << 5);
        lcd_rect(SP_X + sp_i * 2u, WF_Y + wf_row, 2, 1, c);
    }
    if (r > sp_best) {
        sp_best = r;
        sp_best_f = sp_freq(sp_i);
    }
    if (++sp_i >= SP_BINS) {                       /* sweep done: show its strongest bar */
        sp_i = 0;
        wf_row = (uint8_t)(wf_row + 1u < WF_H ? wf_row + 1u : 0);
        lcd_rect(SP_X, WF_Y + wf_row, SP_BINS * 2u, 1, C_TEXT);     /* where the next row goes */
        sp_peak = sp_best_f;
        sp_peak_rssi = sp_best;
        sp_best = 0;
        freq_line(sp_peak, 232, C_TEXT);
        ln_clear(12);
        dbm_text(0, sp_peak_rssi);
        text(&F_MED, 140, 254, ln, C_DIM, C_BG);
        text(&F_MED, 10, 254, "strongest", C_DIM, C_BG);
    }
    rf_hop(sp_freq(sp_i));
}

/* Leave a tool (or the menu) for the home screen. */
static void t_close(void);
static void t_open(void);
static void t_bg_arm(void);
/* ---- S-meter: a big needle meter, like the ones on old base stations --------------------------------
   Scale as the bars on home use it (s_of): S1 at 38, six dB an S unit to S9 at 134, then +10 dB every 20
   up to +60 at 254. S0-S9 take the first 60 % of the arc, +10 to +60 the rest. Angles in 1/4096 turn,
   from 140 degrees (left end) to 40 degrees (right end); sine from the speech table, in between too. */
#define SM_CX 120u
#define SM_CY 232u
#define SM_LEN 116u
static const int8_t tts_sin[256];                 /* the speech sine table, further down */
static uint32_t sm_ang, sm_hold, sm_shown;
static int32_t sm_sin(uint32_t a)                  /* -127..127 */
{
    uint32_t i = (a >> 4) & 255u, f = a & 15u;
    int32_t s0 = tts_sin[i], s1 = tts_sin[(i + 1u) & 255u];
    return s0 + (((s1 - s0) * (int32_t)f) >> 4);
}
static uint32_t sm_angle(uint32_t v)               /* receive level to needle angle */
{
    uint32_t f, r;
    if (v <= 26u)
        f = 0;
    else if (v <= 134u)
        f = udiv((v - 26u) * 600u, 108, &r);
    else
        f = 600u + udiv((v - 134u > 120u ? 120u : v - 134u) * 400u, 120, &r);
    return 1593u - udiv(f * 1138u, 1000, &r);
}
static void sm_point(uint32_t a, uint32_t rad, uint32_t *x, uint32_t *y)
{
    int32_t c = sm_sin(a + 1024u), s = sm_sin(a);
    *x = (uint32_t)((int32_t)SM_CX + (((int32_t)rad * c * 258) >> 15));
    *y = (uint32_t)((int32_t)SM_CY - (((int32_t)rad * s * 258) >> 15));
}
static void sm_ray(uint32_t a, uint32_t r0, uint32_t r1, uint32_t color, uint32_t w)   /* a line along a radius */
{
    uint32_t x0, y0, x1, y1;
    int32_t dx, dy, sx, sy, err;
    sm_point(a, r0, &x0, &y0);
    sm_point(a, r1, &x1, &y1);
    dx = (int32_t)x1 - (int32_t)x0; dy = (int32_t)y1 - (int32_t)y0;
    sx = dx < 0 ? -1 : 1; sy = dy < 0 ? -1 : 1;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    err = dx - dy;
    for (;;) {                                     /* Bresenham */
        lcd_rect(x0, y0, w, w, color);
        if (x0 == x1 && y0 == y1)
            break;
        int32_t e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 = (uint32_t)((int32_t)x0 + sx); }
        if (e2 < dx) { err += dx; y0 = (uint32_t)((int32_t)y0 + sy); }
    }
}
static void sm_title(void)
{
    uint32_t c = mode == M_CH ? ch + 1u : chan_at(freq), k = 0, r, m;
    const char *nm = mode == M_FM ? "FM radio" : c ? CH(c - 1u).name : "VFO";
    ln_clear(26);
    for (uint32_t i = 0; nm[i] && i < 10u; i++)
        ln[k++] = nm[i];
    k += 2u;
    m = udiv(freq, 100000, &r);
    ln_num(k, m, 3, ' ');
    ln[k + 3u] = '.';
    ln_num(k + 4u, udiv(r, 10, &m), 4, '0');
    ln[k + 8u] = 0;
    lcd_rect(0, 28, WIDTH, 22, C_BG);
    text_c(&F_MED, 28, ln, C_TEXT, C_BG);
}
static void sm_open(void)
{
    static const uint8_t lab[8] = { 38, 62, 86, 110, 134, 174, 214, 254 };
    static const char *const txt[8] = { "1", "3", "5", "7", "9", "+20", "+40", "+60" };
    uint32_t x, y;
    in_menu = SCR_SMTR;
    lcd_clear();
    status_top(s_level());
    sm_title();
    rcard(4, 56, 232, 196, C_TILE);
    for (uint32_t i = 0; i < 8u; i++) {             /* the numbers */
        uint32_t w = slen(txt[i]) * 8u;
        sm_point(sm_angle(lab[i]), 146, &x, &y);
        x = x < w / 2u + 6u ? 6u : x + w / 2u > 234u ? 234u - w : x - w / 2u;
        text(&F_S8, x, y - 8u, txt[i], lab[i] > 134u ? C_RED : C_TEXT, C_TILE);
    }
    for (uint32_t a = 455; a <= 1593u; a += 3u) {  /* the arc: white to S9, red above */
        sm_point(a, 134, &x, &y);
        lcd_rect(x, y, 2, 3, a > sm_angle(134) ? C_TEXT : C_RED);
    }
    for (uint32_t v = 38; v <= 254u; v += v < 134u ? 12u : 20u) {   /* ticks: long ones where there is a number */
        uint32_t big = 0;
        for (uint32_t i = 0; i < 8u; i++)
            big |= lab[i] == v;
        sm_ray(sm_angle(v), big ? 122u : 127u, 133, v > 134u ? C_RED : C_TEXT, 2);
    }
    sm_ang = sm_angle(rssi);
    sm_avg = (uint16_t)(rssi << 3);
    sm_ref = 0;
    sm_peak = sm_hold = 0;
    sm_shown = 0xFFFFu;
    sm_ray(sm_ang, 14, SM_LEN, C_ORNG, 3);
    half_disc(SM_CX, SM_CY, 9, 0x4208u, 1);
    sm_update();
}
/* The bottom line of the S-meter screen: what the squelch works from, five times a second: the reading
   (register 0x67), the chip's noise and glitch figures (0x65, 0x63) and the chip's own decision (0x0C bit 1;
   it means something only with Sq = Factory, which gives the chip its thresholds). */
static void sm_numbers(void)
{
    static uint32_t n;
    if (++n < 10u || mode == M_FM)
        return;
    n = 0;
    ln_clear(28);
    ln_str(0, "sig");
    ln_num(4, rssi, 3, ' ');
    ln_str(9, "nz");
    ln_num(12, rf_read(0x65) & 0x7Fu, 3, ' ');
    ln_str(17, "gl");
    ln_num(20, rf_read(0x63) & 0xFFu, 3, ' ');
    ln_str(25, (rf_read(0x0C) & 2u) ? "ON" : "--");
    text(&F_S8, 8, 301, ln, sq_fac ? C_TEXT : C_DIM, C_BG);
}
static void sm_update(void)
{
    uint32_t v = mode == M_FM ? 0 : rssi, t = sm_angle(v), na, r, s, show;
    sm_numbers();
    na = sm_ang + (t > sm_ang ? udiv(t - sm_ang + 2u, 3, &r) : 0u) - (t < sm_ang ? udiv(sm_ang - t + 2u, 3, &r) : 0u);
    if (na != sm_ang && (na > sm_ang + 5u || na + 5u < sm_ang || na == t)) {     /* move the needle */
        sm_ray(sm_ang, 14, SM_LEN, C_TILE, 3);
        sm_ang = na;
        sm_ray(sm_ang, 14, SM_LEN, C_ORNG, 3);
        half_disc(SM_CX, SM_CY, 9, 0x4208u, 1);
    }
    if (v > sm_peak) {
        sm_peak = v;
        sm_hold = 100;                             /* about two seconds */
    } else if (sm_hold)
        sm_hold--;
    else if (sm_peak)
        sm_peak = sm_peak > 4u ? sm_peak - 4u : 0;
    sm_avg = (uint16_t)(sm_avg - (sm_avg >> 3) + v);
    show = v | (s_of(sm_peak) << 9) | ((uint32_t)is_open << 14) | (sm_ref ? (uint32_t)(sm_avg >> 4) << 15 : 0u);
    if (show == sm_shown)
        return;
    sm_shown = show;
    ln_clear(16);                                  /* S9+20   -53 dBm */
    s = s_of(v);
    ln[0] = 'S';
    ln[1] = (char)('0' + (s > 9u ? 9u : s));
    if (s > 9u) { ln[2] = '+'; ln_num(3, (s - 9u) * 10u, 2, '0'); }
    ln[5] = 0;
    lcd_rect(0, 255, WIDTH, 24, C_BG);
    text_c(&F_MED, 255, ln, is_open ? C_GREEN : C_TEXT, C_BG);
    ln_clear(26);
    r = v / 2u;                                    /* dBm = level / 2 - 140 */
    r = r >= 140u ? 0u : 140u - r;
    ln[0] = '-';
    ln_num(1, r, r > 99u ? 3u : 2u, '0');
    na = r > 99u ? 4u : 3u;
    if (sm_ref) {                                  /* antenna compare (8.1): now against antenna A, in dB */
        int32_t d = (int32_t)(sm_avg >> 3) - (int32_t)sm_ref, a = d < 0 ? -d : d;
        ln_str(na, " dBm  vs A ");
        na += 11u;
        ln[na] = d < 0 ? '-' : '+';
        ln_num(na + 1u, (uint32_t)(a + 1) >> 1, (uint32_t)a >= 19u ? 2u : 1u, '0');
        ln_str(na + ((uint32_t)a >= 19u ? 3u : 2u), " dB");
    } else {
        ln_str(na, " dBm   peak S");
        na += 13u;
        s = s_of(sm_peak);
        ln[na] = (char)('0' + (s > 9u ? 9u : s));
        if (s > 9u) { ln[na + 1u] = '+'; ln_num(na + 2u, (s - 9u) * 10u, 2, '0'); }
    }
    lcd_rect(0, 281, WIDTH, 17, C_BG);
    text_c(&F_S8, 281, ln, C_DIM, C_BG);
}

static void hw_release(void);
static void hl_close(void);
static void tool_close(void)
{
    st_txf = 0;
    if (in_menu == SCR_HW)
        hw_release();
    if (in_menu == SCR_LOG)
        hl_close();
    if (in_menu == SCR_FC) {
        rf_write(0x32, 0x0244);                    /* the chip's frequency counter off */
        rf_tune();                                 /* 8.5: and the receive path back to the band tuned */
    }
    if (in_menu == SCR_TEXT)
        t_close();
    if ((in_menu == SCR_GPS || in_menu == SCR_WPT || in_menu == SCR_SAT || in_menu == SCR_APRS || in_menu == SCR_RPT || in_menu == SCR_TEXT) && !gps_keep)
        gps_stop();
    if (in_menu == SCR_SPEC || in_menu == SCR_RANGE) {
        freq = sp_home;
        rf_tune();
    }
    home_draw();
}

static void tool_key(uint32_t k, uint32_t back, uint32_t ok, uint32_t up, uint32_t down, uint32_t p1, uint32_t p2)
{
    if (k == back) {
        tool_close();
        return;
    }
    if (in_menu == SCR_HUNT) {
        if (k == up || k == down) {
            move(k == up);
            freq_line(freq, 40, C_CYAN);
            hunt_peak = 0;
        } else if (k == ok)
            hunt_peak = 0;
        return;
    }
    if (in_menu == SCR_SMTR) {
        if (k == up || k == down) {
            move(k == up);
            sm_title();
        } else if (k == ok) {                      /* antenna A saved: what is heard now is shown against it */
            sm_ref = (uint16_t)((sm_avg >> 3) | (sm_avg >> 3 ? 0u : 1u));
            sm_shown = 0xFFFFFFFFu;
            note("Antenna A saved");
        }
        sm_peak = 0;                               /* any other key: forget the peak */
        return;
    }
    if (k == up || k == down) {                    /* spectrum: shift by a quarter of the width */
        uint32_t d = (SP_BINS / 4u) * steps[sp_step];
        if (k == up && sp_center + d < 59000000u) sp_center += d;
        if (k == down && sp_center > 11000000u + d) sp_center -= d;
        spec_static();
    } else if (k == p1 || k == p2) {
        sp_step = k == p2 ? (sp_step + 1u < NSTEPS ? sp_step + 1 : NSTEPS - 1u) : (sp_step ? sp_step - 1 : 0);
        spec_static();
    } else if (k == ok && sp_peak) {               /* go and listen to the strongest bar, in VFO */
        sp_home = sp_peak;
        in_menu = SCR_HOME;
        freq = sp_peak;
        set_mode(M_VFO);
        home_draw();
    }
}

/* ---- menu ------------------------------------------------------------------------------------ */
enum { MI_BT, MI_MODE, MI_OFFS, MI_SQL, MI_STEP, MI_DEMOD, MI_FMW, MI_MON, MI_SIZE, MI_COLOR, MI_BATT, MI_GPS, MI_TZ, MI_SAVER, MI_CLOSE, MI_CTCSS, MI_DCS, MI_BL, MI_SPEAK, MI_SCAN, MI_SKIPS, MI_WX, MI_SQT, MI_ROGER, MI_MDC, MI_CID, MI_BURST, MI_BUSY, MI_TAIL, MI_VOX, MI_WIDE, MI_AUDIO, MI_TXOFF, MI_CHIP, MI_MIC, MI_SOUND, MI_COUNT, MI_BACKUP, MI_VOICE };
#define MENU_ROWS 5u
#define MENU_Y 56u
#define MENU_H 48u
static void draw_icon(uint32_t i, uint32_t x, uint32_t y, uint32_t fg, uint32_t bg);
static void set_mode(uint32_t m);
static uint32_t bt_sub, bt_si;                     /* the Bluetooth page of Settings is up; its row */

/* a row's value, right-aligned to `right`, never over the label (which ends before `left`): smaller, then cut */
static void row_val(uint32_t left, uint32_t right, uint32_t y, const char *v, uint32_t fg, uint32_t bg)
{
    char t[20];
    uint32_t n = slen(v), m;
    if (right >= left + n * 11u) {
        text(&F_MED, right - n * 11u, y, v, fg, bg);
        return;
    }
    m = right > left ? (right - left) >> 3 : 0;
    if (n > m) n = m;
    if (n > 19u) n = 19u;
    for (uint32_t i = 0; i < n; i++)
        t[i] = v[i];
    t[n] = 0;
    text(&F_S8, right - n * 8u, y + 3u, t, fg, bg);
}

static void menu_row(uint32_t i)
{
    static const char *const label[MI_COUNT] = { "Bluetooth", "Mode", "Offset", "Squelch", "Step", "Modulation", "FM watch", "Monitor", "Size", "Colour", "TX power", "GPS", "Zone", "Saver", "Prio", "CTCSS", "DCS", "Light", "Speak", "Scan", "Skips", "WX alert", "Sq", "Roger", "MDC ID", "Caller ID", "1750 Hz", "Busy lock", "Tail cut", "VOX", "Wide RX", "Audio", "TX", "Chip", "Mic", "Sound" };
    static const char *const color[] = { "Cyan", "Green", "Yellow", "White", "Blue", "Studio", "AU Light" };
    static const uint16_t ico[MI_COUNT] = { C_BLUE, C_BLUE, C_ORNG, C_BLUE, C_GREEN, C_RED, C_BLUE, C_DIM, C_PURP, C_ORNG, C_ORNG, C_BLUE, C_GREEN, C_GREEN, C_RED, C_PURP, C_PURP, C_PURP, C_GREEN, C_GREEN, C_DIM, C_RED, C_BLUE, C_GREEN, C_ORNG, C_ORNG, C_BLUE, C_RED, C_PURP, C_GREEN, C_CYAN, C_RED, [MI_CHIP] = C_CYAN, [MI_MIC] = C_ORNG, [MI_SOUND] = C_GREEN };
    static const uint8_t glyph[MI_COUNT] = { 0, 0, 5, 1, 5, 6, 6, 3, 12, 16, 0, 7, 2, 17, 11, 10, 10, 17, 13, 5, 11, 6, 1, 13, 0, 0, 13, 11, 10, 13, 6, 0, [MI_CHIP] = 6, [MI_MIC] = 13, [MI_SOUND] = 13 };
    uint32_t sel = i == menu_i, bg = sel ? C_SELR : C_TILE, n = 0;
    const char *v = "";
    char num[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    uint32_t my = MENU_Y + (i - menu_top) * MENU_H;
    if (i < menu_top || i >= menu_top + MENU_ROWS)
        return;
    switch (i) {
    case MI_MODE:  v = mode == M_CH ? "Channels" : mode == M_VFO ? "VFO" : "FM radio"; break;
    case MI_SQL:   num[0] = (char)('0' + sql); v = num; break;
    case MI_STEP:  v = step_name[step_i]; break;
    case MI_DEMOD: { static const char *const rn[5] = { "Auto", "Wide FM", "Narrow FM", "AM", "USB" }; v = rn[rxm < 5u ? rxm : 0]; break; }
    case MI_MON:   v = mon ? "On" : "Off"; break;
    case MI_FMW:   v = fmw_off ? "Off" : "On"; break;
    case MI_SIZE:  v = big_text ? "Large" : "Normal"; break;
    case MI_COLOR: v = color[theme]; break;
    case MI_BATT:  v = txp == 0 ? "Low" : txp == 1 ? "Mid" : "High"; break;
    case MI_GPS:
        v = gps_keep ? "Always" : "App only";
        break;
    case MI_TZ:
        if (tz12 >= 2u && tz12 <= 7u) {           /* US zones by name: PST, PDT (switches by itself) ... */
            static const char zn[6][3] = { "H", "AK", "P", "M", "C", "E" };
            num[0] = zn[tz12 - 2u][0];
            n = zn[tz12 - 2u][1] ? 2u : 1u;
            if (n == 2u) num[1] = zn[tz12 - 2u][1];
            num[n] = us_dst() ? 'D' : 'S';
            num[n + 1u] = 'T';
            n = 0;
            v = num;
            break;
        }
        {                                          /* else "UTC-08" */
        uint32_t a = tz12 < 12u ? 12u - tz12 : tz12 - 12u, r, q = udiv(a, 10, &r);
        num[0] = 'U'; num[1] = 'T'; num[2] = 'C';
        num[3] = tz12 < 12u ? '-' : '+';
        num[4] = (char)('0' + q);
        num[5] = (char)('0' + r);
        v = num;
        break;
    }
    case MI_SAVER: v = saver_off ? "Off" : "On"; break;
    case MI_SCAN: { static const char *const gn[5] = { "All", "Ham", "GMRS", "Air", "Other" }; v = gn[scan_grp]; break; }
    case MI_SKIPS: {                               /* how many channels are marked on the radio; OK clears them */
        uint32_t c = 0, r;
        for (uint32_t k = 0; k < NCHAN; k++)
            c += sk_get(k);
        if (c) {
            num[0] = (char)('0' + udiv(c, 100, &r));
            num[1] = (char)('0' + udiv(r, 10, &r));
            num[2] = (char)('0' + r);
            v = num[0] != '0' ? num : num[1] != '0' ? num + 1 : num + 2;
        } else
            v = "None";
        break;
    }
    case MI_WX:    v = wx_on ? "On" : "Off"; break;
    case MI_SQT:   v = sq_fac ? "Factory" : "Classic"; break;
    case MI_CID:   v = cid ? "MDC" : "Off"; break;
    case MI_BURST: v = burst ? "On" : "Off"; break;
    case MI_BUSY:  v = busy_lock ? "On" : "Off"; break;
    case MI_TAIL:  v = tail_on ? "On" : "Off"; break;
    case MI_WIDE:  v = wide_rx ? "On" : "Off"; break;
    case MI_TXOFF: v = RX_LOCK ? "Locked" : tx_off ? "Off" : (wxcfg()->flags & 2u) ? "Wide" : "On"; break;
    case MI_CHIP:  v = !chip_id19 ? "Auto 4829" : chip_set ? "As in 8.4" : "Auto 4819"; break;
    case MI_SOUND: v = cp4819 ? "Classic" : snd_wx ? "Classic" : "Clear"; break;
    case MI_MIC:   num[0] = (char)('0' + mic_level()); num[1] = 0; v = num; break;
    case MI_AUDIO: { static const char *const an[3] = { "Normal", "Low", "High" }; v = an[aud_lv < 3u ? aud_lv : 0]; break; }
    case MI_VOX:   if (vox_lv) { num[0] = (char)('0' + vox_lv); v = num; } else v = "Off"; break;
    case MI_ROGER: v = roger == 2u ? "MDC" : roger ? "Beep" : "Off"; break;
    case MI_MDC: {                                 /* four hex digits; digits on this row type it */
        uint32_t id = mdc_id();
        for (n = 0; n < 4u; n++) {
            uint32_t d = (id >> (12u - 4u * n)) & 15u;
            num[n] = (char)(d < 10u ? '0' + d : 'A' + d - 10u);
        }
        n = 0;
        v = num;
        break;
    }
    case MI_CLOSE:
        if (prio && prio <= NCHAN) {   /* first 7 letters */
            for (n = 0; n < 7u && CH(prio - 1u).name[n]; n++)
                num[n] = CH(prio - 1u).name[n];
            n = 0;
            v = num;
        } else
            v = "Off";
        break;
    case MI_CTCSS: v = (vrx && vrx <= 50u) || (vtone && vtone <= 50u) ? "On" : "Off"; break;
    case MI_DCS:   v = vrx > 50u || vtone > 50u ? "On" : "Off"; break;
    case MI_SPEAK: v = no_speak ? "Off" : "On"; break;
    case MI_BT:    v = bt_on ? "On" : "Off"; break;
    case MI_OFFS: {                                /* the channel's own, or the VFO's */
        static char b[8];
        uint32_t m = mode == M_FM ? before_fm : mode;
        of_fmt(b, m == M_CH ? ch_shift(ch) : vfo_shift());
        v = b;
        break;
    }
    case MI_BACKUP: v = "OK: start"; break;
    case MI_VOICE: v = vc_n ? "Loaded" : "OK: start"; break;
    case MI_BL:    v = bl_i == 0 ? "30 s" : bl_i == 1 ? "60 s" : bl_i == 2 ? "Always" : "15 s"; break;
    default: break;
    }
    rcard(20, my + 3u, 200, 42, bg);
    if (i + 1u < menu_top + MENU_ROWS)
        lcd_rect(62, my + MENU_H - 1u, 162, 1, C_SEG);
    rbox(28, my + 11u, 26, 26, ico[i]);
    if (i == MI_BT)
        bt_rune(34, my + 11u, 2, C_TEXT);          /* the real Bluetooth mark, twice size */
    else
        draw_icon(glyph[i], 29, my + 12u, C_TEXT, ico[i]);
    text(&F_MED, 62, my + 13u, label[i], C_TEXT, bg);
    row_val(68u + slen(label[i]) * 11u, 196, my + 13u, v, i == MI_BT && bt_link ? C_BLUE : C_TEXT, bg);   /* blue: paired */
    text(&F_MED, 202, my + 13u, ">", C_DIM, bg);
}

/* Settings > Bluetooth: on/off, what it is doing, the name the computer sees, the chip check */
#define BT_ROWS 4u
static void bt_prow(uint32_t i)
{
    static const char *const lab[BT_ROWS] = { "Bluetooth", "Status", "Name", "Chip check" };
    uint32_t sel = i == bt_si, bg = sel ? C_SELR : C_TILE, my = MENU_Y + i * MENU_H, fg = C_DIM;
    const char *v = "";
    if (i == 0u)
        v = bt_on ? "On" : "Off", fg = C_TEXT;
    else if (i == 1u)
        v = !bt_on ? "Off" : bt_link ? "Paired" : "Searching", fg = bt_link && bt_on ? C_BLUE : C_DIM;
    else if (i == 2u)
        v = bt_name[0] ? bt_name : "Unknown";
    rcard(20, my + 3u, 200, 42, bg);
    if (i + 1u < BT_ROWS)
        lcd_rect(30, my + MENU_H - 1u, 194, 1, C_SEG);
    text(&F_MED, 32, my + 13u, lab[i], C_TEXT, bg);
    if (i == 0u || i == 3u) {                      /* rows that do something: value and a chevron */
        row_val(38u + slen(lab[i]) * 11u, 196, my + 13u, v, fg, bg);
        text(&F_MED, 202, my + 13u, ">", C_DIM, bg);
    } else
        row_val(38u + slen(lab[i]) * 11u, 212, my + 13u, v, fg, bg);
}
static void bt_page_draw(void)
{
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, "Bluetooth", C_TEXT, C_BG);
    rcard(16, MENU_Y, 208, BT_ROWS * MENU_H, C_TILE);
    for (uint32_t i = 0; i < BT_ROWS; i++)
        bt_prow(i);
    if (bt_link) {
        ln_clear(26);
        if (bt_ok < 2u)
            ln_str(0, "Matching speed...");
        else {
            ln_str(0, "Link speed ");
            ln_num(11, (uint32_t)bt_baud[bt_bi] * 100u, bt_baud[bt_bi] >= 1000u ? 6u : bt_baud[bt_bi] >= 100u ? 5u : 4u, ' ');
        }
        text_c(&F_S8, 262, ln, bt_ok < 2u ? C_ORNG : C_GREEN, C_BG);
    } else
        text_c(&F_S8, 262, "Up/Down: pick   OK: change", C_DIM, C_BG);
    text_c(&F_S8, 280, "back: Settings", C_DIM, C_BG);
}

/* Settings > CTCSS and Settings > DCS (7.5e): what the VFO listens for and what it sends, each its own row
   (bt_sub 2 = CTCSS, 3 = DCS). Receive: the squelch opens only for that tone or code. Transmit: sent with
   the talk button. One sub-audible signal each way: a tone replaces a code and a code a tone. Channels keep
   their own codes; "Ch squelch" says whether they listen for them. # = Off, digits type a value. */
#define TN_ROWS 4u
static const char *tn_str(char *num, uint32_t v, uint32_t dcs)
{
    if (dcs ? (v <= 50u || v > 50u + NDCS) : (!v || v > 50u))
        return "Off";
    if (dcs) {
        uint32_t c = dcs_codes[v - 51u];
        num[0] = 'D';
        num[1] = (char)('0' + ((c >> 6) & 7u));
        num[2] = (char)('0' + ((c >> 3) & 7u));
        num[3] = (char)('0' + (c & 7u));
    } else {
        uint32_t r, hz = udiv(tone_regs[v - 1u][0], 10, &r), q = udiv(hz, 100, &hz);
        num[0] = q ? (char)('0' + q) : ' ';
        num[1] = (char)('0' + udiv(hz, 10, &hz));
        num[2] = (char)('0' + hz);
        num[3] = '.';
        num[4] = (char)('0' + r);
    }
    return num;
}
static void tn_prow(uint32_t i)
{
    static const char *const lab[TN_ROWS] = { "Receive", "Transmit", "Ch squelch", "Auto detect" };
    uint32_t sel = i == bt_si, bg = sel ? C_SELR : C_TILE, my = MENU_Y + i * MENU_H, dcs = bt_sub == 3u;
    char num[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    const char *v = i == 0u ? tn_str(num, vrx, dcs) : i == 1u ? tn_str(num, vtone, dcs) : (i == 2u ? tsq : !at_off) ? "On" : "Off";
    rcard(20, my + 3u, 200, 42, bg);
    if (i + 1u < TN_ROWS)
        lcd_rect(30, my + MENU_H - 1u, 194, 1, C_SEG);
    text(&F_MED, 32, my + 13u, lab[i], C_TEXT, bg);
    row_val(38u + slen(lab[i]) * 11u, 196, my + 13u, v, C_TEXT, bg);
    text(&F_MED, 202, my + 13u, ">", C_DIM, bg);
}
static void tn_page_draw(void)
{
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, bt_sub == 3u ? "DCS" : "CTCSS", C_TEXT, C_BG);
    rcard(16, MENU_Y, 208, TN_ROWS * MENU_H, C_TILE);
    for (uint32_t i = 0; i < TN_ROWS; i++)
        tn_prow(i);
    text_c(&F_S8, 256, "OK P1 P2: change   #: Off", C_DIM, C_BG);
    text_c(&F_S8, 272, bt_sub == 3u ? "or type the code: 0 2 3" : "or type it: 8 8 5, 1 0 0 0", C_DIM, C_BG);
    text_c(&F_S8, 290, "back: Settings", C_DIM, C_BG);
}

static void menu_draw(void)
{
    if (bt_sub) {
        if (bt_sub > 1u)
            tn_page_draw();
        else
            bt_page_draw();
        return;
    }
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, "Settings", C_TEXT, C_BG);
    rcard(16, MENU_Y, 208, MENU_ROWS * MENU_H, C_TILE);
    text_c(&F_S8, 300, "WaveX " FW_VER "  wavexradio.com", C_DIM, C_BG);
    for (uint32_t i = 0; i < MI_COUNT; i++)
        menu_row(i);
}

static void draw_all(void);
static void home_draw(void)
{
    in_menu = SCR_HOME;
    bt_sub = 0;
    lcd_clear();
    lcd_rect(0, 22, WIDTH, 118, C_WALL);
    rcard(6, 30, 228, 166, C_TILE);
    draw_all();
}

static void menu_move(uint32_t down)
{
    uint32_t old = menu_i;
    menu_i = down ? (menu_i + 1 < MI_COUNT ? menu_i + 1 : 0) : (menu_i ? menu_i - 1 : MI_COUNT - 1);
    if (menu_i < menu_top || menu_i >= menu_top + MENU_ROWS) {     /* the list scrolls */
        menu_top = menu_i < menu_top ? menu_i : menu_i - (MENU_ROWS - 1u);
        menu_draw();
        return;
    }
    menu_row(old);
    menu_row(menu_i);
}

static void xf_backup(void);
static void of_put(uint32_t i, uint32_t v);
static uint32_t tt_v, tt_n;
static void menu_change(uint32_t more)
{
    switch (menu_i) {
    case MI_MODE:
        scanning = 0;
        set_mode(more ? (mode == M_FM ? M_CH : mode + 1) : (mode == M_CH ? M_FM : mode - 1));
        before_fm = mode == M_VFO ? M_VFO : M_CH;
        break;
    case MI_OFFS:                                 /* its own screen: type it */
        of_open();
        return;
    case MI_SQL:
        if (more && sql < 9u) sql++;
        if (!more && sql > 0u) sql--;
        if (sq_fac && mode != M_FM)
            sq_set(rxf());
        break;
    case MI_STEP:
        step_i = more ? (step_i + 1u < NSTEPS ? step_i + 1 : 0) : (step_i ? step_i - 1 : NSTEPS - 1u);
        break;
    case MI_DEMOD:                                /* Auto (AM in the air band), FM, narrow FM (receive filter), AM */
        rxm = more ? (rxm < 4u ? rxm + 1u : 0) : (rxm ? rxm - 1u : 4u);
        if (mode != M_FM) {
            rf_tune();
            if (is_open)
                rf_audio(1);
        }
        break;
    case MI_MON:
        mon ^= 1u;
        break;
    case MI_FMW:
        fmw_off ^= 1u;
        if (mode == M_FM) {
            if (fmw_off) {
                if (fmw_open) {
                    fmw_open = 0;
                    squelch(0);
                    R32(GPIOA + BRR) = FM_SEL;
                    fm_tune();
                }
                rf_write(0x30, 0x0000);            /* radio chip idle again */
            } else
                fm_watch_arm();
        }
        break;
    case MI_SIZE:
        big_text ^= 1u;
        menu_draw();
        return;
    case MI_BATT:
        txp = more ? (txp < 2u ? txp + 1 : 0) : (txp ? txp - 1 : 2u);
        break;
    case MI_GPS:
        gps_keep ^= 1u;
        if (gps_keep && !gps_on)
            gps_start();
        if (!gps_keep && gps_on)
            gps_stop();
        break;
    case MI_TZ:
        tz12 = more ? (tz12 < 26u ? tz12 + 1 : 0) : (tz12 ? tz12 - 1 : 26u);
        break;
    case MI_CTCSS:                                 /* their own page: receive, transmit, channels */
    case MI_DCS:
        bt_sub = menu_i == MI_CTCSS ? 2u : 3u;
        bt_si = 0;
        tt_v = tt_n = 0;
        tn_page_draw();
        return;
    case MI_SPEAK:
        no_speak ^= 1u;
        break;
    case MI_BT:                                    /* its own page */
        bt_sub = 1;
        bt_si = 0;
        bt_page_draw();
        return;
    case MI_BL:
        bl_i = more ? ((bl_i + 1u) & 3u) : ((bl_i + 3u) & 3u);
        break;
    case MI_CLOSE:                                /* this channel becomes the priority channel, or none */
        prio = (prio || mode != M_CH) ? 0 : ch + 1u;
        break;
    case MI_SAVER:
        saver_off ^= 1u;
        break;
    case MI_SCAN:
        scan_grp = more ? (scan_grp < 4u ? scan_grp + 1u : 0) : (scan_grp ? scan_grp - 1u : 4u);
        break;
    case MI_SKIPS:                                 /* every channel back into the scan */
        for (uint32_t k = SK_WORD; k < SK_WORD + 13u; k++)
            of_put(k, 0xFFFFu);
        break;
    case MI_SQT:                                   /* the other kind of squelch, from the next look on */
        sq_fac ^= 1u;
        if (mode != M_FM) {
            sq_set(rxf());
            hi = lo = 0;
        }
        break;
    case MI_ROGER:
        roger = more ? (roger < 2u ? roger + 1u : 0) : (roger ? roger - 1u : 2u);
        break;
    case MI_MDC:                                   /* typed with the digit keys; OK / P1 / P2 do nothing */
        break;
    case MI_CID:
        cid ^= 1u;
        t_bg_stop();                               /* the modem is set up afresh for the new kind */
        break;
    case MI_BURST:
        burst ^= 1u;
        break;
    case MI_BUSY:
        busy_lock ^= 1u;
        break;
    case MI_WIDE:                                  /* receive 14-660 and 840-1880 MHz in VFO; transmit unchanged */
        wide_rx ^= 1u;
        if (!wide_rx && mode == M_VFO && (freq < 10000000u || freq >= 60000000u))
            freq = 14652000u;                      /* back inside the normal range: 146.520 */
        break;
    case MI_TXOFF:                                 /* 8.2: Off = the radio never transmits (listen only) */
        tx_off = (uint8_t)((tx_off ^ 1u) | RX_LOCK);
        break;
    case MI_MIC:                                   /* 8.5: microphone level 1-5 (OK / P2 louder, P1 quieter) */
        {
            uint32_t l = mic_level();
            l = more ? (l < 5u ? l + 1u : 1u) : (l > 1u ? l - 1u : 5u);
            mic_lv = (uint8_t)l;
            of_put(MIC_WORD, l);
        }
        break;
    case MI_SOUND:                                 /* 8.5a: WaveX or the DM-32's audio words (FD6818B radios) */
        if (!cp4819) {
            snd_wx ^= 1u;
            of_put(SND_WORD, snd_wx ? 1u : 2u);
            if (!txing) rf_tune();
        }
        break;
    case MI_CHIP:                                  /* 8.4c: only where the chip reads 4819: its own set-up, or the one
                                                      of 8.4; the chip is started again. Nothing to choose on a 4829. */
        if (chip_id19) {
            chip_set ^= 1u;
            t_bg_stop();
            of_put(CHIP_WORD, chip_set);
            rf_start();
            if (mode != M_FM)
                rf_tune();
        }
        break;
    case MI_AUDIO:                                 /* receive audio level: the volume knob gets more room on Low */
        aud_lv = (uint8_t)(more ? (aud_lv < 2u ? aud_lv + 1u : 0) : (aud_lv ? aud_lv - 1u : 2u));
        if (mode != M_FM)
            rf_tune();
        break;
    case MI_TAIL:
        tail_on ^= 1u;
        if (mode != M_FM)
            rf_tune();
        break;
    case MI_VOX:                                   /* Off, 1 (loud voice) ... 5 (soft voice) */
        vox_lv = more ? (vox_lv < 5u ? vox_lv + 1u : 0) : (vox_lv ? vox_lv - 1u : 5u);
        vox_hit = 0;
        if (mode != M_FM)
            rf_tune();
        break;

    case MI_WX:
        wx_on ^= 1u;
        wx_f = 0;                                  /* the channel is chosen afresh */
        wx_last = up_s;
        break;
    case MI_COLOR:
        theme = more ? (theme + 1 < NTHEME ? theme + 1 : 0) : (theme ? theme - 1 : NTHEME - 1u);
        if (theme == 5u && !(stu_fl & 1u)) theme = more ? THEME_AU_LIGHT : 4u;
        pal_load();
        break;
    default:
        home_draw();
        return;
    }
    if (menu_i == MI_MODE || menu_i == MI_COLOR)  /* these alter other rows or the highlight colour */
        for (uint32_t i = 0; i < MI_COUNT; i++)
            menu_row(i);
    else
        menu_row(menu_i);
}

/* Swap the side in use (A or B) with the other one. */
static void ab_switch(void)
{
    uint32_t m = other.mode, c = other.ch, f = other.freq;
    if (mode == M_FM)                              /* FM broadcast: back to the radio first, then the side shown below */
        set_mode(before_fm);
    other.mode = mode;
    other.ch = ch;
    other.freq = freq;
    ab ^= 1u;
    ch = c;
    freq = f;
    entry = nentry = 0;
    scanning = 0;
    set_mode(m);
}

#define K_BACK  0u
#define K_OK    1u
#define K_HASH  7u
#define K_STAR  15u
#define K_UP    16u
#define K_DOWN  17u
#define K_P2    18u
#define K_P1    19u
static const uint8_t digit_of[20] = {
    0xFF,0xFF,0xFF,0xFF, 3,6,9,0xFF, 2,5,8,0, 1,4,7,0xFF, 0xFF,0xFF,0xFF,0xFF
};
/* Settings > Tone (the VFO's): # jumps between the tones and the DCS codes; digits type one directly:
   a tone in tenths of Hz ("885" = 88.5, "1000" = 100.0), a DCS code by its three digits ("023"). */


/* ---- repeater offset screen (hold # on the home screen, or Settings > Offset) ----------------------
   Types the offset for the channel in use (kept for that channel: every repeater keeps its own) or for
   the VFO. Digits: kHz (600, 5000, 1600 ...). Up: plus, down: minus. OK saves, # goes back to the
   channel list's shift (VFO: no offset), back deletes a digit and leaves when there is nothing typed.
   The transmit rules still apply to the frequency that results; the screen shows it before saving. */
static uint32_t of_i, of_val, of_neg, of_typed, of_from;

static void of_put(uint32_t i, uint32_t v)          /* v: kHz + 0x8000, or 0xFFFF for none */
{
    volatile uint16_t *pg = (volatile uint16_t *)OF_PAGE;
    volatile uint16_t *buf = (volatile uint16_t *)0x20003000u;  /* spare memory past the program's 4 KB
                                                                    (the update routine's page buffer) */
    uint32_t acr, ok = 1, fresh = pg[511] != OF_MAGIC, blank = !fresh && pg[i] == 0xFFFFu;
    if (!fresh && pg[i] == v)
        return;
    if (!blank) {                                   /* the place is written (or the page is not ours yet):
                                                       keep the others, erase, write back */
        for (uint32_t j = 0; j < 512u; j++)
            buf[j] = fresh ? 0xFFFFu : pg[j];
        buf[i] = (uint16_t)v;
        buf[511] = OF_MAGIC;
    }
    __asm__ volatile("cpsid i");
    acr = FL_ACR;
    FL_ACR = acr & ~0x10u;
    __asm__ volatile("isb");
    if (FL_CR & 0x80u) {
        FL_KEYR = 0x45670123u;
        FL_KEYR = 0xCDEF89ABu;
    }
    FL_SR = 0x35u;
    if (!blank) {
        ok = fl_wait();
        if (ok) {
            FL_CR |= 2u;
            FL_AR = OF_PAGE;
            FL_CR |= 0x40u;
            ok = fl_wait();
            FL_CR &= ~2u;
        }
    }
    for (uint32_t j = blank ? i : 0; ok && j < (blank ? i + 1u : 512u); j++) {
        uint32_t w = blank ? v : buf[j];
        if (w == 0xFFFFu)
            continue;
        ok = fl_wait();
        if (!ok)
            break;
        FL_CR |= 1u;
        pg[j] = (uint16_t)w;
        ok = fl_wait();
        FL_CR &= ~1u;
    }
    FL_CR |= 0x80u;
    FL_ACR = acr;
    if (gps_on || bt_link)
        __asm__ volatile("cpsie i");
}

static int32_t of_now(void)                         /* the value on the screen, in 10 Hz */
{
    int32_t d = (int32_t)(of_val * 100u);
    return of_neg ? -d : d;
}

static void of_fline(uint32_t y, const char *what, uint32_t f, uint32_t color)
{
    uint32_t r, mhz = udiv(f, 100000, &r);
    ln_clear(11);
    ln_str(0, what);
    ln_num(3, mhz, 3, ' ');
    ln[6] = '.';
    ln_num(7, udiv(r, 10, &r), 4, '0');
    if (color == C_RED)
        ln_str(11, "  no TX");
    lcd_rect(20, y, 200, 18, C_TILE);
    text_c(&F_S8, y, ln, color, C_TILE);
}

static void of_draw_val(void)
{
    char b[8];
    uint32_t f = freq + (uint32_t)of_now();
    uint32_t ok = tx_band_ok(f) && !(of_i < OF_VFO && (CH(of_i).flags & CH_NOTX));
    of_fmt(b, of_now());
    lcd_rect(20, 96, 200, 30, C_TILE);
    text_c(&F_MED, 98, b, of_typed ? C_TEXT : C_ACCENT, C_TILE);
    of_fline(132, "RX ", freq, C_DIM);
    of_fline(152, "TX ", f, ok ? C_GREEN : C_RED);
}

static void of_draw(void)
{
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, "Offset", C_TEXT, C_BG);
    if (of_i < OF_VFO) {
        ln_clear(7);
        ln_str(0, "CH ");
        ln_num(3, CH(of_i).num, 3, '0');
        ln_str(7, CH(of_i).name);
    } else {
        ln_clear(3);
        ln_str(0, of_get(of_i, 1) == 1 ? "VFO  auto (band plan)" : of_i == OF_VFO ? "VFO  VHF" : "VFO  UHF");
    }
    text_c(&F_S8, 62, ln, C_DIM, C_BG);
    rcard(16, 86, 208, 92, C_TILE);
    of_draw_val();
    text_c(&F_S8, 196, "0-9: offset in kHz", C_DIM, C_BG);
    text_c(&F_S8, 214, "Up: +    Down: -", C_DIM, C_BG);
    text_c(&F_S8, 232, of_i < OF_VFO ? "OK: save   #: list value" : "OK: save   #: auto", C_DIM, C_BG);
    text_c(&F_S8, 250, "back: delete / leave", C_DIM, C_BG);
}

static void of_open(void)
{
    uint32_t r, m = mode == M_FM ? before_fm : mode;
    int32_t s;
    if (m == M_CH && ch >= OF_VFO)                 /* 8.4: past channel 200 the shift comes from the list */
        return;
    scanning = 0;
    of_from = in_menu;
    of_i = m == M_CH ? ch : OF_VFO + (freq >= 30000000u);   /* the VFO keeps one for VHF and one for UHF */
    s = of_i < OF_VFO ? ch_shift(of_i) : vfo_shift();
    of_neg = s < 0;
    of_val = udiv((uint32_t)(s < 0 ? -s : s), 100, &r);
    of_typed = 0;
    in_menu = SCR_OFFS;
    of_draw();
}

static void of_close(void)
{
    if (of_from == SCR_MENU) {
        in_menu = SCR_MENU;
        menu_draw();
    } else
        home_draw();
}

static void of_key(uint32_t k)
{
    if (k < 20u && digit_of[k] != 0xFFu) {
        if (!of_typed)
            of_val = 0;
        if (of_val < 10000u)
            of_val = of_val * 10u + digit_of[k];
        if (of_val > 30000u)                        /* 30 MHz at most */
            of_val = 30000u;
        of_typed = 1;
        of_draw_val();
    } else if (k == K_UP || k == K_DOWN) {
        of_neg = k == K_DOWN;
        of_draw_val();
    } else if (k == K_BACK) {
        if (of_typed && of_val) {
            of_val = udiv(of_val, 10, &k);
            of_draw_val();
        } else
            of_close();
    } else if (k == K_OK) {
        rp_f = 0;                                  /* an offset typed by hand wins over the repeater list's */
        of_put(of_i, of_val ? (uint32_t)(0x8000 + (of_neg ? -(int32_t)of_val : (int32_t)of_val)) : 0x8000u);
        of_close();
    } else if (k == K_HASH) {
        rp_f = 0;
        of_put(of_i, 0xFFFFu);
        of_close();
    }
}

/* ---- GPS ------------------------------------------------------------------------------------------
   From the factory program (0x08012FF8, 0x0800A040): the receiver is powered by taking PB0 LOW, and
   talks on USART2 (PA2 transmit, PA3 receive, alternate function 1) at 9600 baud, plain NMEA text.
   Its bytes arrive faster than the main loop turns while the screen is being drawn, so they are taken
   by an interrupt: the loader's vector for USART2 jumps through the pointer at 0x20001008. This is
   the only interrupt this firmware uses, and only while the GPS screen is open. */
#define U2_CR1 R32(0x40004400u)
#define U2_BRR R32(0x4000440Cu)
#define U2_ISR R32(0x4000441Cu)
#define U2_ICR R32(0x40004420u)
#define U2_RDR R32(0x40004424u)
#define NVIC_ISER R32(0xE000E100u)
#define NVIC_ICER R32(0xE000E180u)
#define NVIC_ICPR R32(0xE000E280u)
#define GPS_PWR (1u << 0)                          /* PB0, low = on */
static volatile uint8_t gq[256];
static volatile uint32_t gq_w;
static uint32_t gq_r, gps_bytes, gps_lines, gps_bad, gps_new, gps_view, gps_arrow;
static char gl[100];
static uint32_t gl_n;
static char g_time[9], g_lat[14], g_lon[15], g_alt[8], g_date[9];
static uint32_t g_sats, g_kn10, g_course, g_valid;
static int32_t g_lati, g_loni;                    /* position in 1/10000 minute of arc, south and west negative */

void gps_isr(void)
{
    uint32_t st = U2_ISR;
    if (st & 0x0Fu)
        U2_ICR = 0x0Fu;
    if (st & 0x20u) {
        gq[gq_w & 255u] = (uint8_t)U2_RDR;
        gq_w++;
    }
}

void idle_isr(void)
{
}

/* The loader leaves USART1's receive interrupt switched on (its own update protocol uses it). Whenever this
   firmware is not using it, a byte arriving must still be taken away, or the interrupt would fire again
   and again and freeze everything (5.5 froze that way while asking the Bluetooth chip its name). */
void u1_drain_isr(void)
{
    uint32_t st = U_ISR;
    if (st & 0x0Fu)
        U_ICR = 0x0Fu;
    if (st & 0x20u)
        (void)U_RDR;
}

/* ---- Bluetooth ------------------------------------------------------------------------------------
   From the factory program (0x08012E70, 0x08003914, 0x0800FD06): the module is powered by taking PC5
   HIGH (factory: GPIO_SetBits at 0x08008B66 when the setting is on, ResetBits 0x08008B62 when off;
   5.4-5.6 had this the wrong way round). It is a plain serial bridge to the cable port's USART1, moved
   to PB6 (out) / PB7 (in), alternate function 0, at the same 115200. PA14 reads high while a phone is
   connected; the factory then moves USART1 over and holds PA9 high. Lines of text both ways:
   phone to radio  ?  S  F<hz>  T<message>          radio to phone  #st ...  R<message>  K  X  OK  ERR */
#define BT_PWR (1u << 5)                           /* PC5, high = on */
static volatile uint8_t bq[256];
static volatile uint32_t bq_w;
static uint32_t bq_r, btl_n;
static char btl[64];

static volatile uint32_t bt_bad;                   /* bytes that broke the serial rules: a sign of the wrong speed */
void bt_isr(void)
{
    uint32_t st = U_ISR;
    if (st & 0x0Fu) {
        if (st & 0x06u)
            bt_bad++;
        U_ICR = 0x0Fu;
    }
    if (st & 0x20u) {
        bq[bq_w & 255u] = (uint8_t)U_RDR;
        bq_w++;
    }
    if ((st & 0x80u) && (R32(0x40013800u) & 0x80u)) {   /* room to send */
        if (u1q_r != u1q_w) {
            U_TDR = u1q[u1q_r & 255u];
            u1q_r++;
        } else
            R32(0x40013800u) &= ~0x80u;            /* all sent */
    }
}

static void bt_power(void)
{
    if (bt_on)
        R32(GPIOC + BSRR) = BT_PWR;
    else
        R32(GPIOC + BRR) = BT_PWR;
    make_output(GPIOC, 5);
    R32(GPIOA + MODER) &= ~(3u << 28);             /* PA14: a plain input (it starts as the debug clock) */
    R32(GPIOA + PUPDR) = (R32(GPIOA + PUPDR) & ~(3u << 28)) | (2u << 28);   /* pulled down: reads 0 when off */
}

static void bt_pins(uint32_t on)                   /* USART1 on the Bluetooth module's pins (1) or the cable's (0) */
{
    if (on) {
        R32(GPIOB + 0x20) &= ~0xFF000000u;         /* PB6, PB7: alternate function 0 */
        R32(GPIOB + PUPDR) = (R32(GPIOB + PUPDR) & ~(0xFu << 12)) | (0x5u << 12);
        R32(GPIOB + MODER) = (R32(GPIOB + MODER) & ~(0xFu << 12)) | (0xAu << 12);
        R32(GPIOA + BRR) = 1u << 9;                /* the cable's send pin held LOW, as the factory does */
        make_output(GPIOA, 9);
        make_input_pullup(GPIOA, 10);
    } else {
        R32(GPIOB + BRR) = 1u << 6;                /* the module's receive line held LOW, as the factory does */
        make_output(GPIOB, 6);
        make_input_pullup(GPIOB, 7);
        R32(GPIOA + 0x24) = (R32(GPIOA + 0x24) & ~0xFF0u) | 0x110u;           /* PA9, PA10: function 1 again */
        R32(GPIOA + MODER) = (R32(GPIOA + MODER) & ~(0xFu << 18)) | (0xAu << 18);
    }
}

static void bt_route(uint32_t on)                  /* USART1 to the Bluetooth module (1) or the cable (0) */
{
    __asm__ volatile("cpsid i");
    bt_pins(on);
    u1q_on = 0;
    u1_speed(on ? bt_brr() : cable_brr);
    u1q_on = on;                                   /* linked: what the radio says goes out by interrupt */
    bt_wait = bt_good = bt_bad = 0;
    if (bt_ok < 2u)                                /* a speed once found stays found (until power-off) */
        bt_ok = 0;
    if (on) {
        R32(0x20001004u) = (uint32_t)bt_isr;
        bq_r = bq_w;
        btl_n = 0;
        R32(0x40013800u) |= 0x20u;                 /* receive interrupt */
        NVIC_ICPR = 1u << 27;
        NVIC_ISER = 1u << 27;
    } else {
        NVIC_ICER = 1u << 27;
        R32(0x40013800u) &= ~0x20u;
        R32(0x20001004u) = (uint32_t)u1_drain_isr;
    }
    bt_link = on;
    if (on || gps_on)
        __asm__ volatile("cpsie i");
}

/* Naming the module "UV-32". The factory never talks to the module itself, so which command set it
   understands is not known: ask its name the two common ways, try the common rename commands one by one,
   asking again after each, and stop at the first that sticks. Only while no phone is connected. */
static char bt_rx[40];
static uint32_t bt_rxn;

static void at_cmd(const char *s, uint32_t ms)     /* send, then collect the answer for ms milliseconds */
{
    while (*s)
        put((uint8_t)*s++);
    bt_rxn = 0;
    while (ms--)
        while (!(SYST_CSR & 0x10000u)) {
            uint32_t st = U_ISR;
            if (st & 0x0Fu)
                U_ICR = 0x0Fu;
            if (st & 0x20u) {
                uint32_t b = U_RDR & 0xFFu;
                if (bt_rxn < sizeof bt_rx - 1u)
                    bt_rx[bt_rxn++] = (char)(b >= 0x20u && b < 0x7Fu ? b : b == 13u || b == 10u ? '|' : '.');
            }
        }
    bt_rx[bt_rxn] = 0;
}

static uint32_t at_name(char *out)                 /* "...NAME=xyz|" or "NAME:xyz" -> xyz */
{
    uint32_t n = 0;
    for (uint32_t i = 0; i + 5u <= bt_rxn; i++)
        if (bt_rx[i] == 'N' && bt_rx[i + 1u] == 'A' && bt_rx[i + 2u] == 'M' && bt_rx[i + 3u] == 'E'
            && (bt_rx[i + 4u] == '=' || bt_rx[i + 4u] == ':')) {
            for (i += 5u; i < bt_rxn && bt_rx[i] != '|' && n < 15u; i++)
                out[n++] = bt_rx[i];
            break;
        }
    out[n] = 0;
    return n;
}

static uint32_t streq(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

__attribute__((unused)) static void bt_rename(void)
{
    static const char *const ask[2] = { "AT+NAME?\r\n", "AT+NAME\r\n" };
    static const char *const set[3] = { "AT+NAME=UV-32\r\n", "AT+NAMEUV-32\r\n", "AT+NAMEUV-32" };
    char hi[24], was[16], now[16];
    uint32_t q = 2, ok = 0, tried = 0, i;
    if (bt_link || ((R16(GPIOA + IDR) >> 14) & 1u))
        return;                                    /* a phone is connected: our words would go to it */
    __asm__ volatile("cpsid i");
    R32(0x20001004u) = (uint32_t)u1_drain_isr;
    R32(0x40013800u) &= ~0x20u;                    /* the answers are read here, not by an interrupt */
    NVIC_ICER = 1u << 27;
    NVIC_ICPR = 1u << 27;
    if (gps_on)
        __asm__ volatile("cpsie i");
    tool_bar("BLUETOOTH");
    text(&F_S8, 6, 44, "Checking the chip...", C_DIM, C_BG);
    delay_ms(900);                                 /* the module starting up */
    bt_pins(1);
    at_cmd("AT\r\n", 300);
    for (i = 0; i < 23u && bt_rx[i]; i++)
        hi[i] = bt_rx[i];
    hi[i] = 0;
    was[0] = now[0] = 0;
    for (i = 0; i < 2u && q == 2u; i++) {
        at_cmd(ask[i], 300);
        if (at_name(was))
            q = i;
    }
    if (q < 2u && streq(was, "UV-32"))
        ok = 1;
    else if (q < 2u)
        for (i = 0; i < 3u && !ok; i++) {
            at_cmd(set[i], 500);
            tried++;
            at_cmd(ask[q], 300);
            at_name(now);
            ok = streq(now, "UV-32");
        }
    bt_pins(0);
    if (ok && !tried)
        return;                                    /* already ours: nothing to show */
    if (ok) {                                      /* restart it so it shows the new name */
        R32(GPIOC + BRR) = BT_PWR;
        delay_ms(300);
        R32(GPIOC + BSRR) = BT_PWR;
    }
    text(&F_S8, 6, 44, "Chip answer:        ", C_DIM, C_BG);
    text(&F_S8, 6, 64, hi[0] ? hi : "(nothing)", C_TEXT, C_BG);
    text(&F_S8, 6, 96, "Name was:", C_DIM, C_BG);
    text(&F_S8, 92, 96, was[0] ? was : "?", C_TEXT, C_BG);
    text(&F_S8, 6, 116, "Name now:", C_DIM, C_BG);
    text(&F_S8, 92, 116, now[0] ? now : was[0] ? was : "?", C_TEXT, C_BG);
    text(&F_S8, 6, 150, ok ? "Shows as UV-32 now." : q == 2u ? "The chip did not answer." : "Could not rename it.", ok ? C_GREEN : C_RED, C_BG);
    if (!ok)
        text(&F_S8, 6, 170, "Take a photo of this.", C_DIM, C_BG);
    text(&F_S8, 6, 210, "Press a key.", C_DIM, C_BG);
    while (scan() != K_NONE)
        delay_ms(16);
    while (scan() == K_NONE)
        delay_ms(16);
    while (scan() != K_NONE)
        delay_ms(16);
}

/* Bluetooth check: what the module's wires say, live. Its serial out (PB7) is pulled DOWN here, so it reads
   high only if a powered module drives it; the link pin (PA14) is pulled down too. Restarts the module and
   shows anything it says. OK restart, P1 power on/off, P2 send "AT" at the next speed, back: done. */
static void bt_check(void)
{
    static const uint8_t mul[5] = { 1, 12, 3, 2, 6 };
    static const char *const bn[5] = { "115200", "9600", "38400", "57600", "19200" };
    uint32_t bi = 0, heard = 0, last = K_NONE, tick_ = 0, tn = 0, k;
    char tail[24];
    __asm__ volatile("cpsid i");
    R32(0x20001004u) = (uint32_t)u1_drain_isr;
    R32(0x40013800u) &= ~0x20u;
    NVIC_ICER = 1u << 27;
    NVIC_ICPR = 1u << 27;
    if (gps_on)
        __asm__ volatile("cpsie i");
    if (bt_link)
        bt_route(0);
    tool_bar("BT CHECK");
    text(&F_S8, 6, 236, "OK restart  P1 power", C_DIM, C_BG);
    text(&F_S8, 6, 256, "P2 send AT  back: done", C_DIM, C_BG);
    bt_pins(1);
    R32(GPIOB + PUPDR) = (R32(GPIOB + PUPDR) & ~(3u << 14)) | (2u << 14);
    tail[0] = 0;
    k = 2;                                         /* start with a restart */
    while (scan() != K_NONE)                       /* let go of OK first */
        ;
    for (;;) {
        if (k == 2u) {                             /* restart the module and listen from its first breath */
            R32(GPIOC + BRR) = BT_PWR;
            delay_ms(400);
            R32(GPIOC + BSRR) = BT_PWR;
            heard = tn = 0;
            tail[0] = 0;
        }
        k = 0;
        for (uint32_t ms = 0; ms < 20u; ms++)      /* 20 ms of listening */
            while (!(SYST_CSR & 0x10000u)) {
                uint32_t st = U_ISR;
                if (st & 0x0Fu)
                    U_ICR = 0x0Fu;
                if (st & 0x20u) {
                    uint32_t b = U_RDR & 0xFFu;
                    heard++;
                    if (tn == 22u) {
                        for (uint32_t i = 0; i < 21u; i++)
                            tail[i] = tail[i + 1u];
                        tn = 21;
                    }
                    tail[tn++] = (char)(b >= 0x20u && b < 0x7Fu ? b : '.');
                    tail[tn] = 0;
                }
            }
        if (++tick_ >= 10u) {                      /* the screen, five times a second */
            uint32_t pw = (R16(GPIOC + 0x14) >> 5) & 1u, tx = (R16(GPIOB + IDR) >> 7) & 1u, ln_ = (R16(GPIOA + IDR) >> 14) & 1u;
            tick_ = 0;
            text(&F_S8, 6, 44, pw ? "Power:     ON " : "Power:     OFF", pw ? C_GREEN : C_RED, C_BG);
            text(&F_S8, 6, 66, tx ? "Chip out:  HIGH (alive) " : "Chip out:  LOW (silent) ", tx ? C_GREEN : C_RED, C_BG);
            text(&F_S8, 6, 88, ln_ ? "Link pin:  HIGH (paired) " : "Link pin:  LOW (waiting)", ln_ ? C_GREEN : C_DIM, C_BG);
            ln_clear(26);
            ln_str(0, "Heard:");
            ln_num(11, heard > 9999u ? 9999u : heard, 4, ' ');
            ln_str(16, "bytes");
            text(&F_S8, 6, 110, ln, C_TEXT, C_BG);
            lcd_rect(0, 132, WIDTH, 17, C_BG);
            text(&F_S8, 6, 132, tail[0] ? tail : "(nothing yet)", C_TEXT, C_BG);
            ln_clear(26);
            ln_str(0, "Speed:");
            ln_str(11, bn[bi]);
            text(&F_S8, 6, 166, ln, C_DIM, C_BG);
        }
        uint32_t key = scan();
        if (key == last)
            continue;
        last = key;
        if (key == K_BACK)
            break;
        if (key == K_OK)
            k = 2;
        else if (key == K_P1)
            R32(GPIOC + ((R16(GPIOC + 0x14) >> 5) & 1u ? BRR : BSRR)) = BT_PWR;
        else if (key == K_P2) {                    /* next speed, and ask "AT" there */
            bi = bi + 1u < 5u ? bi + 1u : 0;
            R32(0x40013800u) &= ~1u;
            R32(0x4001380Cu) = cable_brr * mul[bi];
            R32(0x40013800u) |= 1u;
            puts_("AT\r\n");
        }
    }
    while (scan() != K_NONE)                       /* let go of back, so Setup stays open */
        ;
    R32(0x40013800u) &= ~1u;                       /* everything back as it was */
    R32(0x4001380Cu) = cable_brr;
    R32(0x40013800u) |= 1u;
    R32(GPIOB + PUPDR) = (R32(GPIOB + PUPDR) & ~(3u << 14)) | (1u << 14);
    bt_pins(0);
    bt_power();
}

static void bt_line(char c, const char *s, uint32_t n)   /* one line to the phone, when one is connected */
{
    if (!bt_link)
        return;
    put((uint8_t)c);
    for (uint32_t i = 0; i < n && s[i]; i++)
        put((uint8_t)s[i]);
    eol();
}

static void gps_start(void)
{
    __asm__ volatile("cpsid i");
    R32(0x4002101Cu) |= 1u << 17;                 /* USART2 clock */
    R32(GPIOA + 0x20) = (R32(GPIOA + 0x20) & ~0xFF00u) | 0x1100u;       /* PA2, PA3: alternate function 1 */
    R32(GPIOA + PUPDR) = (R32(GPIOA + PUPDR) & ~(3u << 6)) | (1u << 6); /* pull-up on the receive pin */
    R32(GPIOA + MODER) = (R32(GPIOA + MODER) & ~(0xFu << 4)) | (0xAu << 4);
    U2_CR1 = 0;
    U2_BRR = cable_brr * 12u;                     /* the cable port runs at 115200 from the same clock */
    U2_CR1 = 0x0Cu;
    U2_CR1 |= 0x20u;
    U2_CR1 |= 1u;
    R32(0x20001000u) = (uint32_t)idle_isr;        /* the loader's jump table: tick, cable port, GPS port */
    R32(0x20001004u) = bt_link ? (uint32_t)bt_isr : (uint32_t)u1_drain_isr;
    R32(0x20001008u) = (uint32_t)gps_isr;
    R32(0x2000100Cu) = (uint32_t)idle_isr;
    NVIC_ICER = bt_link ? ~(1u << 27) : 0xFFFFFFFFu;   /* every interrupt off except the GPS port (and Bluetooth) */
    NVIC_ICPR = bt_link ? ~(1u << 27) : 0xFFFFFFFFu;
    NVIC_ISER = 1u << 28;
    gq_r = gq_w;
    gl_n = 0;
    gps_bytes = gps_lines = gps_bad = g_fix = g_sats = g_valid = 0;
    g_time[0] = g_lat[0] = g_lon[0] = g_alt[0] = g_date[0] = 0;
    R32(GPIOB + BRR) = GPS_PWR;                   /* power on */
    make_output(GPIOB, 0);
    gps_on = 1;
    __asm__ volatile("cpsie i");
}

static void gps_stop(void)
{
    __asm__ volatile("cpsid i");
    NVIC_ICER = bt_link ? ~(1u << 27) : 0xFFFFFFFFu;
    U2_CR1 = 0;
    R32(GPIOB + BSRR) = GPS_PWR;
    gps_on = 0;
    if (bt_link)
        __asm__ volatile("cpsie i");
}

static uint32_t hexval(char c)
{
    return c >= '0' && c <= '9' ? (uint32_t)(c - '0') : c >= 'A' && c <= 'F' ? (uint32_t)(c - 'A' + 10) : 16u;
}

static void gcopy(char *to, const char *from, uint32_t max)
{
    uint32_t i = 0;
    for (; i + 1 < max && from[i]; i++)
        to[i] = from[i];
    to[i] = 0;
}

static uint32_t gnum10(const char *p)              /* "12.34" -> 123 (tenths) */
{
    uint32_t v = 0;
    while (*p >= '0' && *p <= '9')
        v = v * 10u + (uint32_t)(*p++ - '0');
    v *= 10u;
    if (*p == '.' && p[1] >= '0' && p[1] <= '9')
        v += (uint32_t)(p[1] - '0');
    return v;
}

/* "4758.1234","N" -> "47 58.123 N" (deg = 2 digits) or "122 12.345 W" (deg = 3) */
static void gpos(char *to, const char *v, const char *hemi, uint32_t deg)
{
    uint32_t n = 0, i;
    for (i = 0; v[i]; i++)
        ;
    if (i < deg + 4u) {
        to[0] = 0;
        return;
    }
    for (i = 0; i < deg; i++)
        to[n++] = v[i];
    to[n++] = ' ';
    for (i = deg; v[i] && i < deg + 6u; i++)
        to[n++] = v[i];
    to[n++] = ' ';
    to[n++] = hemi[0] ? hemi[0] : '?';
    to[n] = 0;
}

/* "4758.1234" -> 47 * 600000 + 58.1234 * 10000 */
static int32_t gcoord(const char *v, uint32_t deg)
{
    uint32_t d = 0, m = 0, fr = 0, n = 0, i;
    for (i = 0; i < deg && v[i]; i++)
        d = d * 10u + (uint32_t)(v[i] - '0');
    for (; i < deg + 2u && v[i]; i++)
        m = m * 10u + (uint32_t)(v[i] - '0');
    if (v[i] == '.')
        for (i++; n < 4u && v[i] >= '0' && v[i] <= '9'; i++, n++)
            fr = fr * 10u + (uint32_t)(v[i] - '0');
    for (; n < 4u; n++)
        fr *= 10u;
    return (int32_t)(d * 600000u + m * 10000u + fr);
}

/* One complete line in gl (without the line end): check it, then take what we show. */
static void gps_line(void)
{
    char *f[16];
    uint32_t n = 0, sum = 0, i, star = 0;
    gps_lines++;
    if (gl[0] != '$') {
        gps_bad++;
        return;
    }
    for (i = 1; gl[i] && gl[i] != '*'; i++)
        sum ^= (uint8_t)gl[i];
    star = i;
    if (gl[star] != '*' || hexval(gl[star + 1]) * 16u + hexval(gl[star + 2]) != sum) {
        gps_bad++;
        return;
    }
    gl[star] = 0;
    f[n++] = gl + 1;
    for (i = 1; i < star && n < 16u; i++)
        if (gl[i] == ',') {
            gl[i] = 0;
            f[n++] = gl + i + 1;
        }
    if (f[0][2] == 'G' && f[0][3] == 'G' && f[0][4] == 'A' && n >= 10u) {
        g_fix = (uint32_t)(f[6][0] > '0' && f[6][0] <= '9');
        g_sats = gnum10(f[7]);
        g_sats = (g_sats * 6554u) >> 16;           /* tenths back to a whole number */
        gcopy(g_alt, f[9], sizeof g_alt);
        if (g_fix) {
            g_lati = f[3][0] == 'S' ? -gcoord(f[2], 2) : gcoord(f[2], 2);
            g_loni = f[5][0] == 'W' ? -gcoord(f[4], 3) : gcoord(f[4], 3);
            gpos(g_lat, f[2], f[3], 2);
            gpos(g_lon, f[4], f[5], 3);
        }
        gps_new = 1;
    } else if (f[0][2] == 'R' && f[0][3] == 'M' && f[0][4] == 'C' && n >= 10u) {
        if (f[1][0] && f[1][5]) {                  /* hhmmss -> hh:mm:ss */
            g_time[0] = f[1][0]; g_time[1] = f[1][1]; g_time[2] = ':';
            g_time[3] = f[1][2]; g_time[4] = f[1][3]; g_time[5] = ':';
            g_time[6] = f[1][4]; g_time[7] = f[1][5]; g_time[8] = 0;
        }
        g_valid = f[2][0] == 'A';
        g_kn10 = gnum10(f[7]);
        if (g_valid && g_kn10 >= 10u)              /* one line a second: tenths of a knot, summed */
            trip += g_kn10;
        g_course = (gnum10(f[8]) * 6554u) >> 16;
        if (f[9][0] && f[9][5]) {                  /* ddmmyy -> dd/mm/yy */
            g_date[0] = f[9][0]; g_date[1] = f[9][1]; g_date[2] = '/';
            g_date[3] = f[9][2]; g_date[4] = f[9][3]; g_date[5] = '/';
            g_date[6] = f[9][4]; g_date[7] = f[9][5]; g_date[8] = 0;
        }
        gps_new = 1;
    }
}

/* Called from the main loop: move what the interrupt collected into lines. */
static void gps_poll(void)
{
    while (gq_r != gq_w) {
        char c = (char)gq[gq_r & 255u];
        gq_r++;
        gps_bytes++;
        if (c == '\n' || c == '\r') {
            if (gl_n) {
                gl[gl_n] = 0;
                gps_line();
            }
            gl_n = 0;
        } else if (c == '$') {
            gl[0] = c;
            gl_n = 1;
        } else if (gl_n && gl_n < sizeof gl - 1u)
            gl[gl_n++] = c;
    }
}

/* "hh:mm:ss" in the chosen time zone, or "-" before the receiver knows the time */
/* US zones (tz12 3..7: Alaska to Eastern) move an hour ahead from the 2nd Sunday of March to the
   1st Sunday of November. Worked from the GPS date (UTC), so it can be a few hours off on those two days. */
static uint32_t us_dst(void)
{
    uint32_t d, m, y, r, yy, dow1, first;
    static const uint8_t t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (tz12 < 3u || tz12 > 7u || !g_date[0])
        return 0;
    d = (uint32_t)(g_date[0] - '0') * 10u + (uint32_t)(g_date[1] - '0');
    m = (uint32_t)(g_date[3] - '0') * 10u + (uint32_t)(g_date[4] - '0');
    y = 2000u + (uint32_t)(g_date[6] - '0') * 10u + (uint32_t)(g_date[7] - '0');
    if (m > 3u && m < 11u)
        return 1;
    if (m != 3u && m != 11u)
        return 0;
    yy = m < 3u ? y - 1u : y;                      /* day of the week of the 1st (0 = Sunday) */
    udiv(yy + (yy >> 2) - udiv(yy, 100, &r) + udiv(yy, 400, &r) + t[m - 1u] + 1u, 7, &dow1);
    udiv(7u - dow1, 7, &first);
    first += 1u;                                   /* the first Sunday */
    return m == 3u ? d >= first + 7u : d < first;
}

static void local_time(char *out)
{
    uint32_t h, r;
    if (!g_time[0]) {
        out[0] = '-';
        out[1] = 0;
        return;
    }
    h = (uint32_t)(g_time[0] - '0') * 10u + (uint32_t)(g_time[1] - '0') + tz12 + 12u + us_dst();
    udiv(h, 24, &h);
    gcopy(out, g_time, 9);
    out[0] = (char)('0' + udiv(h, 10, &r));
    out[1] = (char)('0' + r);
}

static const char *const wind8[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
static uint32_t moving(void)
{
    return g_valid && g_kn10 >= 15u;              /* a heading only means something while moving */
}

/* The line at the bottom of the home screen while the GPS runs: "GPS 12mph 235SW   21:39". */
static void draw_gps_home(void)
{
    char b[10];
    uint32_t r;
    if (!gps_on || in_menu)
        return;
    ln_clear(28);
    ln_str(0, "GPS");
    if (g_fix && g_valid) {
        ln_num(4, udiv(udiv(g_kn10 * 1151u, 1000, &r), 10, &r), 3, ' ');
        ln_str(7, "mph");
        if (moving()) {
            ln_num(11, g_course, 3, '0');
            ln_str(14, wind8[udiv(g_course * 2u + 45u, 90, &r) & 7u]);
        }
    } else
        ln_str(4, gps_bytes ? "no fix" : "no data");
    local_time(b);
    if (b[0] != '-' && !big_text) {               /* the clock fits only at the normal text size */
        b[5] = 0;
        ln_str(22, b);
    }
    ln[big_text ? 21 : 28] = 0;
    text(&F_SML, 4, 296, ln, C_DIM, C_BG);
}

/* Compass view: a dial with north at the top and an arrow along the direction of travel. A GPS
   only knows which way it is moving, so there is no arrow while standing still. */
static void compass_arrow(uint32_t d, uint32_t color)
{
    static const int8_t sn[16] = { 0, 24, 45, 59, 64, 59, 45, 24, 0, -24, -45, -59, -64, -59, -45, -24 };
    int32_t sx = sn[d & 15u], cx = sn[(d + 4u) & 15u];
    for (int32_t t = 6; t <= 62; t += 2)
        lcd_rect((uint32_t)(118 + ((sx * t) >> 6)), (uint32_t)(168 - ((cx * t) >> 6)), 5, 5, color);
}

static void compass_draw(void)
{
    char b[10];
    uint32_t r, d = udiv(g_course * 16u + 180u, 360, &r) & 15u;
    gps_new = 0;
    if (gps_arrow != 99u)
        compass_arrow(gps_arrow, C_BG);
    text(&F_MED, 115, 74, "N", C_RED, C_BG);
    text(&F_MED, 206, 158, "E", C_TEXT, C_BG);
    text(&F_MED, 115, 242, "S", C_TEXT, C_BG);
    text(&F_MED, 24, 158, "W", C_TEXT, C_BG);
    lcd_rect(116, 166, 9, 9, C_TEXT);
    ln_clear(21);
    if (moving()) {
        gps_arrow = d;
        compass_arrow(d, C_ACCENT);
        ln_str(0, "Heading");
        ln_num(8, g_course, 3, '0');
        ln_str(12, wind8[udiv(g_course * 2u + 45u, 90, &r) & 7u]);
    } else {
        gps_arrow = 99;
        ln_str(0, g_fix ? "Move to get a heading" : "Waiting for a fix");
    }
    text(&F_MED, 6, 36, ln, moving() ? C_ACCENT : C_DIM, C_BG);
    ln_clear(21);
    if (g_fix && g_valid) {
        ln_num(0, udiv(udiv(g_kn10 * 1151u, 1000, &r), 10, &r), 3, ' ');
        ln[3] = '.';
        ln[4] = (char)('0' + r);
        ln_str(6, "mph");
    }
    local_time(b);
    ln_str(12, b);
    text(&F_MED, 6, 286, ln, C_TEXT, C_BG);
}

static void gps_row(uint32_t row, const char *label, const char *value, uint32_t color)
{
    ln_clear(21);
    ln_str(0, label);
    ln_str(8, value);
    text(&F_MED, 6, 40u + row * 28u, ln, color, C_BG);
}

static void gps_draw(void)
{
    char b[14];
    uint32_t r, q, mph10;
    if (gps_view) {
        compass_draw();
        return;
    }
    gps_new = 0;
    ln_clear(21);
    if (!gps_bytes)
        gps_row(0, "Status", "no data yet", C_RED);
    else if (!g_fix)
        gps_row(0, "Status", "searching", C_FREQ);
    else {                                         /* with the Maidenhead grid locator */
        uint32_t r, lo = (uint32_t)(g_loni + 108000000), la = (uint32_t)(g_lati + 54000000);
        b[0] = 'f'; b[1] = 'i'; b[2] = 'x'; b[3] = ' ';
        b[4] = (char)('A' + udiv(lo, 12000000, &lo));
        b[5] = (char)('A' + udiv(la, 6000000, &la));
        b[6] = (char)('0' + udiv(lo, 1200000, &lo));
        b[7] = (char)('0' + udiv(la, 600000, &la));
        b[8] = (char)('a' + udiv(lo, 50000, &r));
        b[9] = (char)('a' + udiv(la, 25000, &r));
        b[10] = 0;
        gps_row(0, "Status", b, C_GREEN);
    }
    b[0] = (char)('0' + udiv(g_sats, 10, &r)); b[1] = (char)('0' + r); b[2] = 0;
    gps_row(1, "Sats", b, C_TEXT);
    gps_row(2, "Lat", g_lat[0] ? g_lat : "-", C_TEXT);
    gps_row(3, "Lon", g_lon[0] ? g_lon : "-", C_TEXT);
    gps_row(4, "Alt m", g_alt[0] && g_fix ? g_alt : "-", C_TEXT);
    mph10 = udiv(g_kn10 * 1151u, 1000, &r);        /* knots to miles per hour */
    q = udiv(mph10, 10, &r);
    ln_clear(8);
    ln_num(0, q, 3, ' ');
    ln[3] = '.';
    ln[4] = (char)('0' + r);
    gcopy(b, ln, 8);
    gps_row(5, "Mph", g_valid ? b : "-", C_TEXT);
    if (moving()) {
        ln_clear(10);
        ln_num(0, g_course, 3, '0');
        ln_str(4, wind8[udiv(g_course * 2u + 45u, 90, &r) & 7u]);
        gcopy(b, ln, 10);
        gps_row(6, "Heading", b, C_ACCENT);
    } else
        gps_row(6, "Heading", "- (still)", C_DIM);
    local_time(b);
    gps_row(7, "Time", b, C_TEXT);
    ln_clear(28);
    ln_str(0, "Trip");
    q = udiv(trip, 313, &r);                       /* to hundredths of a mile */
    ln_num(5, udiv(q, 100, &r), 4, ' ');
    ln[9] = '.';
    ln_num(10, r, 2, '0');
    ln_str(13, "mi  P1: 0");
    ln[22] = 0;
    text(&F_SML, 6, 272, ln, C_DIM, C_BG);
    hint(6, 300, "OK: compass   back: home");
}

static void gps_show(uint32_t view)
{
    gps_view = view;
    gps_arrow = 99;
    tool_bar(view ? "COMPASS" : "GPS");
    gps_draw();
}

static void gps_open(void)
{
    in_menu = SCR_GPS;
    if (!gps_on)
        gps_start();
    gps_show(0);
}

/* ---- range scanner: sweep a band over and over and keep a list of where signals were found ------- */
static const struct { char name[8]; uint32_t lo, hi; uint16_t step; } bands[] = {
    {"2 m", 14400000, 14800000, 1250}, {"70 cm", 44000000, 45000000, 2500}, {"GMRS", 46255000, 46272500, 1250},
    {"MURS", 15182000, 15460000, 1250}, {"Marine", 15600000, 15740000, 2500}, {"Air", 11800000, 13700000, 2500},
    {"1.25 m", 22200000, 22500000, 2000}, {"MilAir", 22500000, 40000000, 2500}, {"VFO+-1", 0, 0, 0}
};
#define NBANDS (sizeof bands / sizeof bands[0])
#define NHITS 8u
static struct { uint32_t f; uint16_t level, seen; } hits[NHITS];
static uint32_t rg_f, rg_lo, rg_hi, rg_step, rg_bins;
static uint8_t rg_band, rg_wait, rg_dirty;

static void rg_list(void)
{
    rg_dirty = 0;
    for (uint32_t i = 0; i < NHITS; i++) {
        ln_clear(21);
        ln[0] = (char)('1' + i);
        if (hits[i].f) {
            uint32_t r, lv = s_of(hits[i].level), mhz = udiv(hits[i].f, 100000, &r);
            ln_num(2, mhz, 3, ' ');
            ln[5] = '.';
            ln_num(6, udiv(r, 10, &r), 4, '0');
            ln[11] = 'S';
            ln[12] = (char)('0' + (lv > 9u ? 9u : lv));
            if (lv > 9u)
                ln[13] = '+';
            ln[15] = 'x';
            ln_num(16, hits[i].seen, 3, ' ');
        }
        text(&F_MED, 6, 88u + i * 24u, ln, hits[i].f ? C_TEXT : C_DIM, C_BG);
    }
}

static void rg_setup(void)
{
    if (bands[rg_band].lo) {
        rg_lo = bands[rg_band].lo;
        rg_hi = bands[rg_band].hi;
        rg_step = bands[rg_band].step;
    } else {                                       /* one megahertz either side of where the radio was */
        rg_lo = sp_home > 11000000u ? sp_home - 100000u : 10000000u;
        rg_hi = sp_home < 58900000u ? sp_home + 100000u : 59900000u;
        rg_step = steps[step_i];
    }
    for (uint32_t i = 0; i < NHITS; i++)
        hits[i].f = 0;
    tool_bar("RANGE SCAN");
    ln_clear(21);
    ln_str(0, "Band");
    ln_str(5, bands[rg_band].name);
    text(&F_MED, 6, 34, ln, C_CYAN, C_BG);
    hint(6, 284, "P1 P2: band   OK: clear list");
    hint(6, 301, "1-8: listen there  back: exit");
    rg_f = rg_lo;
    rg_wait = rg_bins = 0;
    rg_list();
    rf_hop(rg_f);
}

static void rg_open(void)
{
    if (mode == M_FM)
        set_mode(before_fm);
    scanning = 0;
    if (is_open)
        squelch(0);
    in_menu = SCR_RANGE;
    sp_home = freq;
    rg_setup();
}

/* Called every 2 ms: one frequency every 8 ms. */
static void rg_tick(void)
{
    uint32_t r, i, low = 0;
    if (++rg_wait < 4u)
        return;
    rg_wait = 0;
    r = rf_read(0x67) & 0x1FFu;
    if (r >= sq_look(rg_f)) {                      /* as strong as the squelch setting asks for */
        for (i = 0; i < NHITS && hits[i].f != rg_f; i++)
            ;
        if (i < NHITS) {
            if (r > hits[i].level) hits[i].level = (uint16_t)r;
            if (hits[i].seen < 999u) hits[i].seen++;
        } else {
            for (i = 0; i < NHITS; i++) {          /* a free place, or else the weakest one if this is stronger */
                if (!hits[i].f) { low = i; break; }
                if (hits[i].level < hits[low].level) low = i;
            }
            if (!hits[low].f || r > hits[low].level) {
                hits[low].f = rg_f;
                hits[low].level = (uint16_t)r;
                hits[low].seen = 1;
            }
        }
        rg_dirty = 1;
    }
    rg_f += rg_step;
    if (rg_f > rg_hi)
        rg_f = rg_lo;
    if ((++rg_bins & 31u) == 0) {
        freq_line(rg_f, 58, C_DIM);
        if (rg_dirty)
            rg_list();
    }
    rf_hop(rg_f);
}

static void rg_key(uint32_t k)
{
    if (k == K_BACK)
        tool_close();
    else if (k == K_P1 || k == K_P2) {
        rg_band = k == K_P2 ? (rg_band + 1 < NBANDS ? rg_band + 1 : 0) : (rg_band ? rg_band - 1 : NBANDS - 1);
        rg_setup();
    } else if (k == K_OK)
        rg_setup();
    else if (k < 20u && digit_of[k] >= 1u && digit_of[k] <= NHITS && hits[digit_of[k] - 1u].f) {
        sp_home = hits[digit_of[k] - 1u].f;        /* listen there, in VFO */
        in_menu = SCR_HOME;
        freq = sp_home;
        set_mode(M_VFO);
        home_draw();
    }
}

/* ---- GPS waypoints: six saved places, with distance and direction from where you are ---------------
   Kept in their own flash page (0x0801F800), written with the same register sequence as the settings. */
#define WP_PAGE 0x0801F800u
#define NWP 6u
#define WP_NONE 0x7FFFFFFF
static struct { int32_t lat, lon; } wp[NWP];
static uint32_t wp_i;

static void wp_load(void)
{
    const int32_t *p = (const int32_t *)WP_PAGE;
    for (uint32_t i = 0; i < NWP; i++) {
        wp[i].lat = p[0] == 0x31305057 ? p[1 + 2 * i] : WP_NONE;   /* "WP01" */
        wp[i].lon = p[0] == 0x31305057 ? p[2 + 2 * i] : 0;
    }
}

static void wp_store(void)
{
    uint32_t acr, ok, img[1 + 2 * NWP];
    volatile uint16_t *p = (volatile uint16_t *)WP_PAGE;
    img[0] = 0x31305057u;
    for (uint32_t i = 0; i < NWP; i++) {
        img[1 + 2 * i] = (uint32_t)wp[i].lat;
        img[2 + 2 * i] = (uint32_t)wp[i].lon;
    }
    __asm__ volatile("cpsid i");
    acr = FL_ACR;
    FL_ACR = acr & ~0x10u;
    __asm__ volatile("isb");
    if (FL_CR & 0x80u) {
        FL_KEYR = 0x45670123u;
        FL_KEYR = 0xCDEF89ABu;
    }
    FL_SR = 0x35u;
    ok = fl_wait();
    if (ok) {
        FL_CR |= 2u;
        FL_AR = WP_PAGE;
        FL_CR |= 0x40u;
        ok = fl_wait();
        FL_CR &= ~2u;
    }
    for (uint32_t i = 0; ok && i < 2u * (1 + 2 * NWP); i++) {
        uint32_t h = (img[i >> 1] >> ((i & 1u) * 16u)) & 0xFFFFu;
        if (h == 0xFFFFu)
            continue;
        ok = fl_wait();
        if (!ok)
            break;
        FL_CR |= 1u;
        p[i] = (uint16_t)h;
        ok = fl_wait();
        FL_CR &= ~1u;
    }
    FL_CR |= 0x80u;
    FL_ACR = acr;
    if (gps_on || bt_link)
        __asm__ volatile("cpsie i");
}

static uint32_t isqrt(uint32_t n)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > n)
        b >>= 2;
    for (; b; b >>= 2) {
        if (n >= r + b) {
            n -= r + b;
            r = (r >> 1) + b;
        } else
            r >>= 1;
    }
    return r;
}

/* Distance (hundredths of a mile) and compass bearing (degrees) from here to waypoint i; 0 if too
   far apart for this arithmetic (beyond about 200 miles). Positions are in 1/10000 minute of arc. */
static uint32_t geo(int32_t lat0, int32_t lon0, int32_t lat1, int32_t lon1, uint32_t *brg)
{
    static const uint16_t cosq[10] = { 1024, 1008, 962, 887, 784, 658, 512, 350, 178, 0 };
    int32_t dy = lat1 - lat0, dx = lon1 - lon0;
    uint32_t ax, ay, s = 0, r, a, lat = (uint32_t)(lat0 < 0 ? -lat0 : lat0), d10, c, d;
    if (dx > 2000000 || dx < -2000000 || dy > 2000000 || dy < -2000000)
        return 0;
    d10 = udiv(lat, 6000000, &r);                  /* tens of degrees, and how far into the next ten */
    if (d10 > 8u) d10 = 8u;
    c = cosq[d10] - udiv((cosq[d10] - cosq[d10 + 1]) * (r >> 10), 5859, &a);
    ax = (uint32_t)(dx < 0 ? -dx : dx);
    ax = ((ax >> 4) * c) >> 6;                     /* east-west shrinks with latitude */
    ay = (uint32_t)(dy < 0 ? -dy : dy);
    while (ax > 30000u || ay > 30000u) {
        ax >>= 1;
        ay >>= 1;
        s++;
    }
    d = isqrt(ax * ax + ay * ay) << s;             /* in units of 0.1852 m */
    if (ay >= ax) {
        r = ay ? udiv(ax << 10, ay, &a) : 0;
        a = (r * (46080u + ((16036u * (1024u - r)) >> 10))) >> 20;
    } else {
        r = udiv(ay << 10, ax, &a);
        a = 90u - ((r * (46080u + ((16036u * (1024u - r)) >> 10))) >> 20);
    }
    *brg = dx >= 0 ? (dy >= 0 ? a : 180u - a) : (dy < 0 ? 180u + a : (a ? 360u - a : 0));
    d = udiv(d * 1151u, 100000, &r);
    return d ? d : 1;
}
static uint32_t wp_calc(uint32_t i, uint32_t *brg)
{
    return geo(g_lati, g_loni, wp[i].lat, wp[i].lon, brg);
}
static void tool_close(void);
static void home_draw(void);
static void gps_stop(void);

/* ---- repeaters near here (7.2) --------------------------------------------------------------------------
   The app REPEAT lists the five repeaters of the list closest to the GPS position (the last one known when
   there is no fix at the moment), with shift, tone, distance and direction. OK goes there in VFO with that
   shift and tone set and the call sign as the name. Typing or dialling a listed repeater's frequency in VFO
   does the same by itself (the nearest repeater on that frequency). P1/P2: all, 2 m only, 70 cm only. */
#define RP_ROWS 5u
static struct { uint32_t d; uint16_t i, brg; } rp_top[RP_ROWS];
static uint32_t rp_pos(void)                       /* 1: a position is known (rp_lat, rp_lon) */
{
    if (g_fix) {
        rp_lat = g_lati;
        rp_lon = g_loni;
        rp_has = 1;
    }
    return rp_has;
}
static void rp_take(uint32_t i)
{
    const Rptr *r = RP_R(i);
    uint32_t k;
    rp_f = r->f;
    rp_shift = r->shift;
    rp_tone = r->tone <= 50u ? r->tone : 0;
    for (k = 0; k < 6u && r->name[k]; k++)
        rp_name[k] = r->name[k];
    rp_name[k] = 0;
}
static void rp_match(void)                         /* the list is sorted by frequency: halve down to it */
{
    uint32_t lo = 0, hi = RP_N, best = 0xFFFFFFFFu, bi = hi, pos = rp_pos(), b, woke;
    rp_f = 0;
    if (!hi)
        return;
    woke = xf_wake();
    while (lo < hi) {
        uint32_t m = (lo + hi) >> 1;
        if (RP_R(m)->f + 60u < freq)                /* within 600 Hz counts: six typed digits cannot say 145.2375 */
            lo = m + 1u;
        else
            hi = m;
    }
    for (; lo < RP_N; lo++) {
        const Rptr *r = RP_R(lo);
        uint32_t d;
        if (r->f > freq + 60u)
            break;
        d = pos ? geo(rp_lat, rp_lon, r->lat, r->lon, &b) : 0;
        if (!d)
            d = 0xFFFFFFF0u;                       /* no position, or out of reach: the first one listed */
        if (d < best) {
            best = d;
            bi = lo;
        }
    }
    if (bi < RP_N) {
        rp_take(bi);
        freq = rp_f;
    }
    if (woke)
        hw_release();
}
static void rp_find(void)                          /* the nearest ones into rp_top, closest first */
{
    static int32_t at[2];
    static uint8_t at_b;                           /* the band it was worked out for, plus one */
    uint32_t n = RP_N, woke;
    int32_t dx, dy;
    if (!rp_pos()) {
        rp_cnt = 0;
        return;
    }
    dx = rp_lat - at[0];
    dy = rp_lon - at[1];
    if (at_b == rp_band + 1u && dx > -3000 && dx < 3000 && dy > -3000 && dy < 3000)
        return;                                    /* same band, within half a kilometre of last time: the list stands */
    at[0] = rp_lat;
    at[1] = rp_lon;
    at_b = (uint8_t)(rp_band + 1u);
    rp_cnt = 0;
    woke = xf_wake();
    for (uint32_t i = 0; i < n; i++) {
        const Rptr *r = RP_R(i);
        uint32_t b, d, j;
        if ((rp_band == 1u && r->f >= 30000000u) || (rp_band == 2u && r->f < 30000000u))
            continue;
        d = geo(rp_lat, rp_lon, r->lat, r->lon, &b);
        if (!d)                                    /* beyond what the arithmetic reaches, about 200 miles */
            continue;
        j = rp_cnt;
        if (j == RP_ROWS) {
            if (d >= rp_top[RP_ROWS - 1u].d)
                continue;
            j = RP_ROWS - 1u;
        }
        for (; j > 0 && rp_top[j - 1u].d > d; j--)
            rp_top[j] = rp_top[j - 1u];
        rp_top[j].d = d;
        rp_top[j].i = (uint16_t)i;
        rp_top[j].brg = (uint16_t)b;
        if (rp_cnt < RP_ROWS)
            rp_cnt++;
    }
    if (woke)
        hw_release();
}
static void rp_draw(void)
{
    static const char *const bn[3] = { "all", "2 m", "70 cm" };
    uint32_t r, q;
    gps_new = 0;
    rp_find();
    rp_fixed = g_fix;
    if (rp_i >= rp_cnt)
        rp_i = 0;
    ln_clear(21);
    ln_str(0, !RP_N ? "No list loaded" : g_fix ? "GPS fix" : rp_has ? "Last position" : "Waiting for GPS");
    ln_str(20u - slen(bn[rp_band]), bn[rp_band]);
    lcd_rect(0, 30, WIDTH, 26, C_BG);
    text(&F_MED, 10, 32, ln, !RP_N ? C_RED : g_fix ? C_GREEN : C_FREQ, C_BG);
    for (uint32_t row = 0; row < RP_ROWS; row++) {
        uint32_t y = 58u + row * 42u, sel = row == rp_i && row < rp_cnt, bg = sel ? C_SELR : C_BG;
        lcd_rect(0, y, WIDTH, 41, bg);
        if (row >= rp_cnt)
            continue;
        const Rptr *e = RP_R(rp_top[row].i);
        ln_clear(21);
        ln_num(0, udiv(e->f, 100000, &r), 3, ' ');
        ln[3] = '.';
        ln_num(4, udiv(r, 10, &q), 4, '0');
        for (q = 0; q < 6u && e->name[q]; q++)
            ln[10u + q] = e->name[q];
        text(&F_MED, 10, y + 1u, ln, C_TEXT, bg);
        ln_clear(28);
        of_short(0, e->shift);
        if (e->tone && e->tone <= 50u) {
            uint32_t hz = udiv(tone_regs[e->tone - 1u][0], 10, &r);
            ln_num(7, hz, 3, ' ');
            ln[10] = '.';
            ln[11] = (char)('0' + r);
        } else
            ln_str(7, "no tone");
        ln_num(15, udiv(rp_top[row].d, 100, &r), 3, ' ');
        ln[18] = '.';
        ln[19] = (char)('0' + udiv(r, 10, &q));
        ln_str(21, "mi");
        ln_str(24, wind8[udiv(rp_top[row].brg * 2u + 45u, 90, &r) & 7u]);
        text(&F_S8, 10, y + 24u, ln, sel ? C_TEXT : C_DIM, bg);
    }
}
static void rp_open(void)
{
    in_menu = SCR_RPT;
    if (!gps_on)
        gps_start();
    rp_i = 0;
    rp_seen = up_s;
    tool_bar("REPEATERS");
    hint(10, 274, "OK: tune it in");
    hint(10, 291, "P2: band   back: exit");
    rp_draw();
}
static void rp_key(uint32_t k)
{
    if (k == K_BACK)
        tool_close();
    else if ((k == K_UP || k == K_DOWN) && rp_cnt) {
        rp_i = k == K_DOWN ? (rp_i + 1u < rp_cnt ? rp_i + 1u : 0) : (rp_i ? rp_i - 1u : rp_cnt - 1u);
        rp_draw();
    } else if (k == K_P1 || k == K_P2) {
        rp_band = k == K_P2 ? (rp_band < 2u ? rp_band + 1u : 0) : (rp_band ? rp_band - 1u : 2u);
        rp_i = 0;
        rp_draw();
    } else if (k == K_OK && rp_i < rp_cnt) {       /* there, in VFO, with its shift and tone */
        uint32_t i = rp_top[rp_i].i;
        if (!gps_keep)
            gps_stop();
        in_menu = SCR_HOME;
        rp_take(i);
        freq = rp_f;
        set_mode(M_VFO);
        home_draw();
    }
}

static void wp_draw(void)
{
    uint32_t r, b = 0, d;
    gps_new = 0;
    ln_clear(21);
    ln_str(0, g_fix ? "You have a GPS fix" : "No GPS fix yet");
    text(&F_MED, 6, 34, ln, g_fix ? C_GREEN : C_FREQ, C_BG);
    for (uint32_t i = 0; i < NWP; i++) {
        uint32_t sel = i == wp_i, bg = sel ? C_ACCENT : C_BG, fg = sel ? 0x0000u : C_TEXT;
        ln_clear(21);
        ln[0] = (char)('1' + i);
        if (wp[i].lat == WP_NONE)
            ln_str(2, "empty");
        else if (!g_fix)
            ln_str(2, "saved");
        else if (!(d = wp_calc(i, &b)))
            ln_str(2, "far away");
        else {
            ln_num(2, udiv(d, 100, &r), 3, ' ');
            ln[5] = '.';
            ln_num(6, r, 2, '0');
            ln_str(8, "mi");
            ln_num(11, b, 3, '0');
            ln_str(15, wind8[udiv(b * 2u + 45u, 90, &r) & 7u]);
        }
        text(&F_MED, 6, 64u + i * 26u, ln, fg, bg);
    }
}

static void wp_open(void)
{
    in_menu = SCR_WPT;
    if (!gps_on)
        gps_start();
    tool_bar("WAYPOINTS");
    hint(6, 250, "up/down: choose");
    hint(6, 267, "P2: save this spot here");
    hint(6, 284, "P1: delete   back: exit");
    wp_draw();
}

static void wp_key(uint32_t k)
{
    if (k == K_BACK)
        tool_close();
    else if (k == K_UP || k == K_DOWN) {
        wp_i = k == K_DOWN ? (wp_i + 1 < NWP ? wp_i + 1 : 0) : (wp_i ? wp_i - 1 : NWP - 1);
        wp_draw();
    } else if (k == K_P2 && g_fix) {
        wp[wp_i].lat = g_lati;
        wp[wp_i].lon = g_loni;
        wp_store();
        wp_draw();
    } else if (k == K_P1 && wp[wp_i].lat != WP_NONE) {
        wp[wp_i].lat = WP_NONE;
        wp_store();
        wp_draw();
    }
}

static void game_over(void)
{
    text_c(&F_MED, 140, " GAME OVER  OK ", C_TEXT, C_RED);
}

/* ---- Snake --------------------------------------------------------------------------------------- */
#define SN_W 20u
#define SN_H 22u
#define SN_MAX 240u
#define sn_body ((uint16_t *)0x20002F10u)       /* 8.5: the games keep their boards in the spare memory (see CHX_KEY) */
static uint32_t sn_head, sn_len, sn_dir, sn_want, sn_food, sn_div, sn_dead, sn_score, sn_seed;

static void sn_cell(uint32_t c, uint32_t color)
{
    uint32_t x, y = udiv(c, SN_W, &x);
    lcd_rect(x * 12u, 30u + y * 12u, 11, 11, color);
}

static uint32_t sn_on_body(uint32_t c)
{
    for (uint32_t i = 0; i < sn_len; i++) {
        uint32_t r;
        udiv(sn_head + SN_MAX - i, SN_MAX, &r);
        if (sn_body[r] == c)
            return 1;
    }
    return 0;
}

static void sn_place_food(void)
{
    do {
        sn_seed = sn_seed * 1103515245u + 12345u;
        udiv(sn_seed >> 16, SN_W * SN_H, &sn_food);
    } while (sn_on_body(sn_food));
    sn_cell(sn_food, C_RED);
}

static void sn_score_show(void)
{
    ln_clear(8);
    ln_num(0, sn_score, 3, ' ');
    text(&F_MED, 190, 3, ln, C_TEXT, C_BAR);
}

static void sn_new(void)
{
    tool_bar("SNAKE");
    lcd_rect(0, 294, WIDTH, 2, C_BAR);
    hint(4, 300, "arrows P1 P2 steer  back exit");
    sn_len = 4;
    sn_head = 3;
    sn_dir = sn_want = 1;                          /* 0 up, 1 right, 2 down, 3 left */
    sn_dead = sn_score = sn_div = 0;
    for (uint32_t i = 0; i < 4; i++) {
        sn_body[i] = (uint16_t)(10u * SN_W + 6u + i);
        sn_cell(sn_body[i], C_GREEN);
    }
    sn_place_food();
    sn_score_show();
}

static void sn_open(void)
{
    in_menu = SCR_SNAKE;
    sn_new();
}

/* Called every 2 ms; the snake moves every 140 ms at first and faster as it grows. */
static void sn_tick(void)
{
    uint32_t x, y, c, r, pace = sn_len < 44u ? 70u - sn_len : 26u;
    sn_seed++;
    if (sn_dead || ++sn_div < pace)
        return;
    sn_div = 0;
    if (((sn_want + 2u) & 3u) != sn_dir)           /* no turning straight back into itself */
        sn_dir = sn_want;
    y = udiv(sn_body[sn_head], SN_W, &x);
    if ((sn_dir == 0 && y == 0) || (sn_dir == 2 && y == SN_H - 1u) || (sn_dir == 3 && x == 0) || (sn_dir == 1 && x == SN_W - 1u))
        sn_dead = 1;
    else {
        c = sn_dir == 0 ? sn_body[sn_head] - SN_W : sn_dir == 2 ? sn_body[sn_head] + SN_W : sn_dir == 1 ? sn_body[sn_head] + 1u : sn_body[sn_head] - 1u;
        if (c != sn_food) {                        /* the tail moves on, unless food was eaten */
            udiv(sn_head + SN_MAX - (sn_len - 1u), SN_MAX, &r);
            sn_cell(sn_body[r], C_BG);
            sn_len--;
        }
        if (sn_on_body(c))
            sn_dead = 1;
        else {
            udiv(sn_head + 1u, SN_MAX, &sn_head);
            sn_body[sn_head] = (uint16_t)c;
            sn_len++;
            sn_cell(c, C_GREEN);
            if (c == sn_food) {
                sn_score++;
                sn_score_show();
                if (sn_len < SN_MAX - 1u)
                    sn_place_food();
            }
        }
    }
    if (sn_dead)
        game_over();
}

static void sn_key(uint32_t k)
{
    uint32_t d = k < 20u ? digit_of[k] : 0xFFu;
    if (k == K_BACK)
        tool_close();
    else if (k == K_OK) {
        if (sn_dead)
            sn_new();
    } else if (k == K_UP || d == 2u)
        sn_want = 0;
    else if (k == K_P2 || d == 6u)
        sn_want = 1;
    else if (k == K_DOWN || d == 8u)
        sn_want = 2;
    else if (k == K_P1 || d == 4u)
        sn_want = 3;
}

/* ---- Pac-Man: 19 x 21 maze of 12-pixel tiles, three ghosts --------------------------------------------
   The maze is stored as its left half (columns 0-9, column 9 the middle) and mirrored. '#' wall, '.' dot,
   'o' power pill, '-' the ghost-house door (ghosts only), ' ' empty. Row 9 wraps round at the sides. */
#define PM_W 19u
#define PM_H 21u
static const char pm_map[PM_H][11] = {
    "##########", "#........#", "#o##.###.#", "#.........", "#.##.#.###", "#....#...#", "####.### #",
    "   #.#    ", "####.# ##-", "    .  #  ", "####.# ###", "   #.#    ", "####.# ###", "#........#",
    "#.##.###.#", "#o.#......", "##.#.#.###", "#....#...#", "#.######.#", "#.........", "##########" };
#define pm_dots ((uint32_t *)0x200031B8u)
static uint8_t pm_x[4], pm_y[4], pm_d[4];          /* 0 = Pac-Man, 1-3 ghosts; direction 0 up 1 right 2 down 3 left */
static uint32_t pm_want, pm_div, pm_gdiv, pm_fright, pm_score, pm_lives, pm_left, pm_dead, pm_seed, pm_pace;
static const uint16_t pm_col[4] = { 0xFFE0, 0xF800, 0xFC18, 0x07FF };
static const uint8_t pm_disc[10] = { 4, 8, 10, 10, 10, 10, 10, 10, 8, 4 };

static char pm_at(uint32_t x, uint32_t y)
{
    return pm_map[y][x < 10u ? x : 18u - x];
}
static uint32_t pm_wall(uint32_t x, uint32_t y, uint32_t ghost)
{
    char c = pm_at(x, y);
    return c == '#' || (c == '-' && !ghost);
}
static void pm_cell(uint32_t x, uint32_t y)
{
    uint32_t px = 6u + x * 12u, py = 30u + y * 12u;
    if (pm_at(x, y) == '#') {
        lcd_rect(px, py, 12, 12, 0x18B7u);
        return;
    }
    lcd_rect(px, py, 12, 12, 0);
    if (pm_at(x, y) == '-')
        lcd_rect(px, py + 5u, 12, 2, 0xFC18u);
    if ((pm_dots[y] >> x) & 1u) {
        if (pm_at(x, y) == 'o')
            rbox(px + 1u, py, 10, 12, 0xFDB6u);
        else
            lcd_rect(px + 5u, py + 5u, 2, 2, 0xFDB6u);
    }
}
static void pm_actor(uint32_t i)
{
    uint32_t px = 7u + pm_x[i] * 12u, py = 31u + pm_y[i] * 12u, c = i && pm_fright ? 0x211Fu : pm_col[i];
    for (uint32_t r = 0; r < 10u; r++) {
        uint32_t w = i && r > 3u ? 10u : pm_disc[r];
        lcd_rect(px + ((10u - w) >> 1), py + r, w, 1, c);
    }
    if (!i) {                                      /* the mouth, towards where it is going */
        uint32_t d = pm_d[0];
        lcd_rect(d == 1u ? px + 5u : d == 3u ? px : px + 4u, d == 0u ? py : d == 2u ? py + 5u : py + 4u,
                 d & 1u ? 5u : 2u, d & 1u ? 2u : 5u, 0);
    } else {
        lcd_rect(px + 2u, py + 9u, 2, 1, 0);
        lcd_rect(px + 6u, py + 9u, 2, 1, 0);
        lcd_rect(px + 2u, py + 3u, 2, 3, C_TEXT);
        lcd_rect(px + 6u, py + 3u, 2, 3, C_TEXT);
    }
}
static void pm_show(void)
{
    ln_clear(21);
    ln_str(0, "SCORE");
    ln_num(6, pm_score, 6, '0');
    ln_str(14, "LIVES");
    ln[20] = (char)('0' + pm_lives);
    text(&F_MED, 4, 290, ln, C_TEXT, C_BG);
}
static void pm_home(void)                          /* everyone back to the start */
{
    static const uint8_t sx[4] = { 9, 9, 8, 10 }, sy[4] = { 15, 7, 9, 9 };
    for (uint32_t i = 0; i < 4u; i++) {
        pm_cell(pm_x[i], pm_y[i]);
        pm_x[i] = sx[i];
        pm_y[i] = sy[i];
        pm_d[i] = i ? 0 : 3;
    }
    pm_want = 3;
    pm_fright = 0;
}
static void pm_level(void)
{
    pm_left = 0;
    for (uint32_t y = 0; y < PM_H; y++) {
        pm_dots[y] = 0;
        for (uint32_t x = 0; x < PM_W; x++) {
            char c = pm_at(x, y);
            if (c == '.' || c == 'o') {
                pm_dots[y] |= 1u << x;
                pm_left++;
            }
            pm_cell(x, y);
        }
    }
    pm_home();
}
static void pm_new(void)
{
    lcd_clear();
    tool_bar("PAC-MAN");
    pm_score = pm_dead = 0;
    pm_lives = 3;
    pm_pace = 44;
    pm_level();
    pm_show();
}
static void pm_open(void)
{
    in_menu = SCR_PAC;
    pm_new();
}
static uint32_t pm_next(uint32_t i, uint32_t d, uint32_t *nx, uint32_t *ny)   /* 1 if the way is open */
{
    uint32_t x = pm_x[i], y = pm_y[i];
    if (d == 1u) x = x == PM_W - 1u ? 0 : x + 1u;
    else if (d == 3u) x = x ? x - 1u : PM_W - 1u;
    else if (d == 0u) y--;
    else y++;
    *nx = x;
    *ny = y;
    return !pm_wall(x, y, i);
}
static void pm_hit(void)                           /* ghosts caught, or Pac-Man caught */
{
    for (uint32_t g = 1; g < 4u; g++) {
        if (pm_x[g] != pm_x[0] || pm_y[g] != pm_y[0])
            continue;
        if (pm_fright) {
            pm_x[g] = 9;
            pm_y[g] = 9;
            pm_score += 200;
            pm_show();
        } else {
            if (pm_lives) pm_lives--;
            pm_show();
            if (!pm_lives) {
                pm_dead = 1;
                game_over();
                return;
            }
            pm_home();
            return;
        }
    }
}
static void pm_tick(void)
{
    uint32_t nx, ny;
    pm_seed++;
    if (pm_dead)
        return;
    if (++pm_div >= pm_pace) {                     /* Pac-Man */
        pm_div = 0;
        if (pm_next(0, pm_want, &nx, &ny))
            pm_d[0] = (uint8_t)pm_want;
        if (pm_next(0, pm_d[0], &nx, &ny)) {
            pm_cell(pm_x[0], pm_y[0]);
            pm_x[0] = (uint8_t)nx;
            pm_y[0] = (uint8_t)ny;
            if ((pm_dots[ny] >> nx) & 1u) {
                pm_dots[ny] &= ~(1u << nx);
                pm_left--;
                if (pm_at(nx, ny) == 'o') {
                    pm_score += 50;
                    pm_fright = 40;
                } else
                    pm_score += 10;
                pm_show();
                if (!pm_left) {
                    if (pm_pace > 28u) pm_pace -= 4u;
                    pm_level();
                }
            }
        }
        pm_actor(0);
        pm_hit();
    }
    if (++pm_gdiv >= pm_pace + 6u + (pm_fright ? 30u : 0u)) {   /* ghosts, slower when blue */
        pm_gdiv = 0;
        if (pm_fright)
            pm_fright--;
        for (uint32_t g = 1; g < 4u; g++) {
            uint32_t best = 9, bd = 0xFFFFFFFFu, tx = pm_x[0], ty = pm_y[0];
            if (pm_y[g] == 9u && pm_x[g] >= 8u && pm_x[g] <= 10u) { tx = 9; ty = 7; }   /* leave the house */
            else if (g == 2u) { tx = pm_x[0] + (pm_d[0] == 1u ? 4u : pm_d[0] == 3u ? (uint32_t)-4 : 0u); ty = pm_y[0] + (pm_d[0] == 2u ? 4u : pm_d[0] == 0u ? (uint32_t)-4 : 0u); }
            else if (g == 3u && (pm_seed & 3u) == 0u) { tx = 18u - pm_x[0]; ty = 20u - pm_y[0]; }
            for (uint32_t d = 0; d < 4u; d++) {
                uint32_t dist;
                if (((d + 2u) & 3u) == pm_d[g] || !pm_next(g, d, &nx, &ny))
                    continue;
                if (pm_fright) {
                    pm_seed = pm_seed * 1103515245u + 12345u;
                    dist = pm_seed >> 16;
                } else {
                    int32_t dx = (int32_t)nx - (int32_t)tx, dy = (int32_t)ny - (int32_t)ty;
                    dist = (uint32_t)(dx * dx + dy * dy);
                }
                if (dist < bd) { bd = dist; best = d; }
            }
            if (best == 9u)
                best = (pm_d[g] + 2u) & 3u;
            if (pm_next(g, best, &nx, &ny)) {
                pm_cell(pm_x[g], pm_y[g]);
                pm_x[g] = (uint8_t)nx;
                pm_y[g] = (uint8_t)ny;
                pm_d[g] = (uint8_t)best;
            }
        }
        for (uint32_t i = 0; i < 4u; i++)
            pm_actor(i);
        pm_hit();
    }
}
static void pm_key(uint32_t k)
{
    uint32_t d = k < 20u ? digit_of[k] : 0xFFu;
    if (k == K_BACK)
        tool_close();
    else if (k == K_OK) {
        if (pm_dead)
            pm_new();
    } else if (k == K_UP || d == 2u)
        pm_want = 0;
    else if (k == K_P2 || d == 6u)
        pm_want = 1;
    else if (k == K_DOWN || d == 8u)
        pm_want = 2;
    else if (k == K_P1 || d == 4u)
        pm_want = 3;
}

/* ---- Flappy: like the real one. Any key flaps; fly through the gaps. Sky, green pipes with lips, ground.
   Positions in 1/16 pixel; one frame every 9 main-loop passes. */
#define FL_TOP 30
#define FL_GND 290
#define FL_SKY 0x4E39u
#define FL_GAP 84u
static int32_t fl_y, fl_v;
static uint32_t fl_px, fl_gap, fl_div, fl_score, fl_dead, fl_seed, fl_best, fl_go;
static void fl_bird(uint32_t on)
{
    uint32_t y = (uint32_t)(fl_y >> 4);
    if (!on) {
        lcd_rect(58, y, 22, 16, FL_SKY);
        return;
    }
    rbox(58, y, 18, 15, 0xFEA0u);                  /* body */
    lcd_rect(60, y + 7u, 8, 5, 0xFFF0u);           /* wing */
    lcd_rect(69, y + 3u, 4, 4, C_TEXT);            /* eye */
    lcd_rect(71, y + 4u, 2, 2, 0);
    lcd_rect(74, y + 8u, 6, 4, 0xFA00u);           /* beak */
}
static void fl_pipes(uint32_t x, uint32_t old)    /* draw the pipe at x; clear what it left at old */
{
    if (old > x && x + 44u < 240u)                 /* the strip it moved off */
        lcd_rect(x + 44u, FL_TOP, old - x, FL_GND - FL_TOP, FL_SKY);
    if (x >= 240u)
        return;
    {
        uint32_t w = x + 44u > 240u ? 240u - x : 44u, bw = w > 2u ? w - 2u : w;
        lcd_rect(x + 2u, FL_TOP, bw > 40u ? 40u : bw, fl_gap - 14u - FL_TOP, 0x5E8Au);            /* top pipe */
        lcd_rect(x, fl_gap - 14u, w, 14, 0x4D06u);                                             /* its lip */
        lcd_rect(x, fl_gap + FL_GAP, w, 14, 0x4D06u);                                          /* bottom lip */
        lcd_rect(x + 2u, fl_gap + FL_GAP + 14u, bw > 40u ? 40u : bw, FL_GND - fl_gap - FL_GAP - 14u, 0x5E8Au);
    }
}
static void fl_show(void)
{
    ln_clear(4);
    ln_num(0, fl_score, 3, ' ');
    text_c(&F_MED, 36, ln, C_TEXT, FL_SKY);
    ln_clear(10);
    ln_str(0, "best ");
    ln_num(5, fl_best, 3, ' ');
    text(&F_S8, 150, 300, ln, 0x8A22u, 0xDEB2u);
}
static void fl_new(void)
{
    lcd_clear();
    tool_bar("FLAPPY");
    lcd_rect(0, FL_TOP, WIDTH, FL_GND - FL_TOP, FL_SKY);
    lcd_rect(0, FL_GND, WIDTH, 4, 0x5E8Au);
    lcd_rect(0, FL_GND + 4u, WIDTH, 320u - FL_GND - 4u, 0xDEB2u);
    fl_y = 140 << 4;
    fl_v = 0;
    fl_px = 300;
    fl_gap = 120;
    fl_score = fl_dead = fl_go = 0;
    fl_show();
    fl_bird(1);
    text_c(&F_S8, 200, " press any key ", C_TEXT, FL_SKY);
}
static void fl_open(void)
{
    in_menu = SCR_FLAP;
    fl_new();
}
static void fl_tick(void)
{
    uint32_t old = fl_px;
    fl_seed++;
    if (fl_dead || !fl_go || ++fl_div < 9u)
        return;
    fl_div = 0;
    fl_bird(0);
    fl_v += 9;                                     /* gravity */
    if (fl_v > 110) fl_v = 110;
    fl_y += fl_v;
    fl_px -= 2u;                                   /* the pipes scroll 2 pixels a frame */
    if (fl_px > 400u) {                            /* off the left: a new pipe on the right */
        uint32_t r;
        fl_seed = fl_seed * 1103515245u + 12345u;
        udiv(fl_seed >> 16, 130, &r);
        fl_gap = 60u + r;
        lcd_rect(0, FL_TOP, 48, FL_GND - FL_TOP, FL_SKY);
        fl_px = 240;
        old = 240;
    }
    fl_pipes(fl_px, old);
    if (fl_px + 44u == 56u) {
        fl_score++;
        if (fl_score > fl_best) fl_best = fl_score;
        fl_show();
    }
    fl_bird(1);
    {
        uint32_t y = (uint32_t)(fl_y >> 4);
        if (fl_y < (FL_TOP << 4) || y + 15u > FL_GND ||
            (fl_px < 76u && fl_px + 44u > 58u && (y < fl_gap || y + 15u > fl_gap + FL_GAP))) {
            fl_dead = 1;
            game_over();
        }
    }
}
static void fl_key(uint32_t k)
{
    if (k == K_BACK)
        tool_close();
    else if (fl_dead) {
        if (k == K_OK)
            fl_new();
    } else {
        if (!fl_go) {
            fl_go = 1;
            lcd_rect(0, 200, WIDTH, 17, FL_SKY);
        }
        fl_v = -95;                                /* flap */
    }
}

#if !WX_PAGER
/* ---- Tetris: 10 x 20 well of 13-pixel cells. P1/P2 or 4/6 move, Up/2/OK turn, Down/8 drop. ------------ */
#define TR_X 10u
#define TR_Y 32u
#define tr_well ((uint16_t *)0x2000320Cu)
#define tr_c ((uint8_t (*)[10])0x200030F0u)                     /* colour of each landed cell */
static uint32_t tr_p, tr_r, tr_x, tr_div, tr_score, tr_lines, tr_dead, tr_seed, tr_fast, tr_nx;
static int32_t tr_y;
static const uint16_t tr_shape[7] = { 0x0F00, 0x0660, 0x0E40, 0x0C60, 0x06C0, 0x0E80, 0x0E20 };   /* I O T Z S L J, 4x4 */
static const uint16_t tr_col[7] = { 0x07FF, 0xFFE0, 0xA01F, 0xF800, 0x07E0, 0xFC00, 0x001F };
static uint32_t tr_bits(uint32_t p, uint32_t r)    /* the shape turned r quarter turns */
{
    uint32_t b = tr_shape[p];
    if (p == 1u) return b;
    while (r--) {
        uint32_t n = 0;
        for (uint32_t y = 0; y < 4u; y++)
            for (uint32_t x = 0; x < 4u; x++)
                if (b & (0x8000u >> (y * 4u + x)))
                    n |= 0x8000u >> (x * 4u + (3u - y));
        b = n;
        while (!(b & 0xF000u)) b <<= 4;           /* keep it at the top left */
        while (!(b & 0x8888u)) b <<= 1;
    }
    return b;
}
static uint32_t tr_fits(uint32_t r, uint32_t px, int32_t py)
{
    uint32_t b = tr_bits(tr_p, r);
    for (uint32_t i = 0; i < 16u; i++)
        if (b & (0x8000u >> i)) {
            uint32_t x = px + (i & 3u);
            int32_t y = py + (int32_t)(i >> 2);
            if (x >= 10u || y >= 20 || (y >= 0 && (tr_well[y] >> x) & 1u))
                return 0;
        }
    return 1;
}
static void tr_piece(uint32_t c)
{
    uint32_t b = tr_bits(tr_p, tr_r);
    for (uint32_t i = 0; i < 16u; i++)
        if (b & (0x8000u >> i)) {
            int32_t y = tr_y + (int32_t)(i >> 2);
            if (y >= 0)
                lcd_rect(TR_X + (tr_x + (i & 3u)) * 13u, TR_Y + (uint32_t)y * 13u, 12, 12, c ? tr_col[tr_p] : C_BG);
        }
}
static void tr_draw_well(void)
{
    for (uint32_t y = 0; y < 20u; y++)
        for (uint32_t x = 0; x < 10u; x++)
            lcd_rect(TR_X + x * 13u, TR_Y + y * 13u, 12, 12, (tr_well[y] >> x) & 1u ? tr_col[tr_c[y][x]] : C_BG);
}
static void tr_show(void)
{
    ln_clear(6);
    ln_num(0, tr_score, 5, ' ');
    text(&F_S8, 152, 36, "SCORE", C_DIM, C_BG);
    text(&F_MED, 150, 54, ln, C_TEXT, C_BG);
    ln_num(0, tr_lines, 5, ' ');
    text(&F_S8, 152, 86, "LINES", C_DIM, C_BG);
    text(&F_MED, 150, 104, ln, C_TEXT, C_BG);
}
static void tr_next(void)
{
    uint32_t r;
    tr_p = tr_nx;
    tr_seed = tr_seed * 1103515245u + 12345u;
    udiv(tr_seed >> 16, 7, &tr_nx);
    text(&F_S8, 152, 140, "NEXT", C_DIM, C_BG);    /* the next piece, small */
    lcd_rect(152, 160, 52, 26, C_BG);
    for (uint32_t i = 0; i < 8u; i++)
        if (tr_shape[tr_nx] & (0x8000u >> i))
            lcd_rect(152u + (i & 3u) * 13u, 160u + (i >> 2) * 13u, 12, 12, tr_col[tr_nx]);
    tr_r = 0;
    tr_x = 3;
    tr_y = 0;
    (void)r;
    if (!tr_fits(0, 3, 0)) {
        tr_dead = 1;
        game_over();
    } else
        tr_piece(1);
}
static void tr_new(void)
{
    lcd_clear();
    tool_bar("TETRIS");
    lcd_rect(TR_X - 3u, TR_Y, 2, 262, C_SEG);
    lcd_rect(TR_X + 130u, TR_Y, 2, 262, C_SEG);
    lcd_rect(TR_X - 3u, TR_Y + 260u, 135, 2, C_SEG);
    text(&F_S8, 150, 250, "4 6 move", C_DIM, C_BG);
    text(&F_S8, 150, 268, "2 turn", C_DIM, C_BG);
    text(&F_S8, 150, 286, "8 drop", C_DIM, C_BG);
    tr_seed += up_s;
    udiv(tr_seed, 7, &tr_nx);
    for (uint32_t y = 0; y < 20u; y++) tr_well[y] = 0;
    tr_score = tr_lines = tr_dead = tr_fast = 0;
    tr_draw_well();
    tr_show();
    tr_next();
}
static void tr_open(void)
{
    in_menu = SCR_TET;
    tr_new();
}
static void tr_land(void)
{
    uint32_t b = tr_bits(tr_p, tr_r), got = 0;
    for (uint32_t i = 0; i < 16u; i++)
        if (b & (0x8000u >> i) && tr_y + (int32_t)(i >> 2) >= 0)
        {
            tr_well[tr_y + (int32_t)(i >> 2)] |= (uint16_t)(1u << (tr_x + (i & 3u)));
            tr_c[tr_y + (int32_t)(i >> 2)][tr_x + (i & 3u)] = (uint8_t)tr_p;
        }
    for (int32_t y = 19; y >= 0; y--)
        if (tr_well[y] == 0x3FFu) {                /* a full line goes; everything above drops */
            for (int32_t k = y; k > 0; k--) {
                tr_well[k] = tr_well[k - 1];
                for (uint32_t x = 0; x < 10u; x++) tr_c[k][x] = tr_c[k - 1][x];
            }
            tr_well[0] = 0;
            got++;
            y++;
        }
    if (got) {
        tr_lines += got;
        tr_score += got * got * 100u;
        tr_draw_well();
    } else
        tr_piece(1);
    tr_score += 1;
    tr_show();
    tr_fast = 0;
    tr_next();
}
static void tr_tick(void)
{
    uint32_t pace = tr_lines < 40u ? 120u - tr_lines * 2u : 40u;
    tr_seed++;
    if (tr_dead || ++tr_div < (tr_fast ? 4u : pace))
        return;
    tr_div = 0;
    if (tr_fits(tr_r, tr_x, tr_y + 1)) {
        tr_piece(0);
        tr_y++;
        tr_piece(1);
    } else
        tr_land();
}
static void tr_key(uint32_t k)
{
    uint32_t d = k < 20u ? digit_of[k] : 0xFFu, nr = (tr_r + 1u) & 3u;
    if (k == K_BACK) {
        tool_close();
        return;
    }
    if (tr_dead) {
        if (k == K_OK)
            tr_new();
        return;
    }
    tr_piece(0);
    if ((k == K_P1 || d == 4u) && tr_x && tr_fits(tr_r, tr_x - 1u, tr_y))
        tr_x--;
    else if ((k == K_P2 || d == 6u) && tr_fits(tr_r, tr_x + 1u, tr_y))
        tr_x++;
    else if ((k == K_UP || k == K_OK || d == 2u) && tr_fits(nr, tr_x, tr_y))
        tr_r = nr;
    else if (k == K_DOWN || d == 8u)
        tr_fast = 1;
    tr_piece(1);
}

#endif

/* ---- speech: a very small formant voice ------------------------------------------------------------
   Text is turned into phonemes with a short word list and letter rules, and each phoneme into sound:
   three sine waves at its formant frequencies, restarted at every pulse of the voice and fading through
   the pulse, plus hiss for the noisy sounds. 8000 samples a second go to tts_out(), -127..127. */
static const int8_t tts_sin[256] = {0,3,6,9,12,16,19,22,25,28,31,34,37,40,43,46,49,51,54,57,60,63,65,68,71,73,76,78,81,83,85,88,90,92,94,96,98,100,102,104,106,107,109,111,112,113,115,116,117,118,120,121,122,122,123,124,125,125,126,126,126,127,127,127,127,127,127,127,126,126,126,125,125,124,123,122,122,121,120,118,117,116,115,113,112,111,109,107,106,104,102,100,98,96,94,92,90,88,85,83,81,78,76,73,71,68,65,63,60,57,54,51,49,46,43,40,37,34,31,28,25,22,19,16,12,9,6,3,0,-3,-6,-9,-12,-16,-19,-22,-25,-28,-31,-34,-37,-40,-43,-46,-49,-51,-54,-57,-60,-63,-65,-68,-71,-73,-76,-78,-81,-83,-85,-88,-90,-92,-94,-96,-98,-100,-102,-104,-106,-107,-109,-111,-112,-113,-115,-116,-117,-118,-120,-121,-122,-122,-123,-124,-125,-125,-126,-126,-126,-127,-127,-127,-127,-127,-127,-127,-126,-126,-126,-125,-125,-124,-123,-122,-122,-121,-120,-118,-117,-116,-115,-113,-112,-111,-109,-107,-106,-104,-102,-100,-98,-96,-94,-92,-90,-88,-85,-83,-81,-78,-76,-73,-71,-68,-65,-63,-60,-57,-54,-51,-49,-46,-43,-40,-37,-34,-31,-28,-25,-22,-19,-16,-12,-9,-6,-3};
enum { K_VOICED = 1, K_HISS_S = 2, K_HISS_SH = 4, K_HISS_LOW = 6, K_HISSMASK = 6, K_STOP = 8, K_SILENT = 16 };
typedef struct { char code; uint8_t f1, f2, f3, a12, a3n, dur, kind; } Phon;   /* formants in units of 16 Hz; dur in 5 ms */
static const Phon phons[] = {
    /* vowels */
    {'i', 17, 143, 188, 0xF8, 0x50, 24, K_VOICED}, {'I', 24, 124, 159, 0xF9, 0x50, 16, K_VOICED},
    {'e', 33, 115, 155, 0xFA, 0x50, 18, K_VOICED}, {'a', 41, 108, 151, 0xFA, 0x50, 22, K_VOICED},
    {'A', 46, 68, 153, 0xFC, 0x40, 24, K_VOICED},  {'O', 36, 53, 151, 0xFC, 0x30, 24, K_VOICED},
    {'U', 28, 64, 140, 0xFA, 0x30, 16, K_VOICED},  {'u', 19, 54, 140, 0xF9, 0x30, 22, K_VOICED},
    {'^', 40, 74, 149, 0xFB, 0x40, 16, K_VOICED},  {'R', 31, 84, 106, 0xFB, 0x60, 22, K_VOICED},
    /* glides, liquids, nasals */
    {'w', 19, 38, 138, 0xB6, 0x20, 12, K_VOICED},  {'y', 16, 129, 189, 0xB6, 0x40, 12, K_VOICED},
    {'r', 19, 66, 86, 0xB8, 0x50, 13, K_VOICED},   {'l', 23, 81, 169, 0xB6, 0x30, 13, K_VOICED},
    {'m', 17, 63, 138, 0x93, 0x10, 14, K_VOICED},  {'n', 17, 106, 163, 0x93, 0x20, 14, K_VOICED},
    {'N', 17, 144, 172, 0x93, 0x20, 15, K_VOICED},
    /* fricatives: the low nibble of a3n is the hiss level */
    {'s', 20, 100, 160, 0x00, 0x0B, 20, K_HISS_S}, {'S', 20, 110, 160, 0x00, 0x0C, 20, K_HISS_SH},
    {'f', 20, 80, 150, 0x00, 0x04, 18, 0},         {'T', 20, 90, 160, 0x00, 0x03, 18, 0},
    {'h', 30, 90, 150, 0x00, 0x04, 12, K_HISS_LOW},
    {'z', 15, 87, 158, 0x62, 0x17, 16, K_VOICED | K_HISS_S}, {'Z', 15, 110, 150, 0x62, 0x18, 16, K_VOICED | K_HISS_SH},
    {'v', 14, 69, 130, 0x72, 0x12, 14, K_VOICED},  {'D', 19, 88, 158, 0x72, 0x12, 12, K_VOICED},
    /* stops: dur is the closed time; the burst follows */
    {'p', 20, 60, 140, 0x00, 0x09, 12, K_STOP | K_HISS_LOW}, {'t', 20, 110, 170, 0x00, 0x0C, 12, K_STOP | K_HISS_S},
    {'k', 20, 110, 130, 0x00, 0x0B, 13, K_STOP | K_HISS_SH},
    {'b', 14, 60, 140, 0x30, 0x06, 9, K_STOP | K_VOICED | K_HISS_LOW}, {'d', 14, 106, 163, 0x30, 0x08, 9, K_STOP | K_VOICED | K_HISS_S},
    {'g', 14, 120, 130, 0x30, 0x07, 9, K_STOP | K_VOICED | K_HISS_SH},
    {' ', 30, 90, 150, 0x00, 0x00, 14, K_SILENT},  {',', 30, 90, 150, 0x00, 0x00, 50, K_SILENT},
};
#define NPHON (sizeof phons / sizeof phons[0])

static void tts_out(int32_t s);

static struct { int32_t f[3], a[3], na, lift, tlift; uint32_t ph[3], gt, period, lfsr, frames, stress, question; int32_t w1, w2; } ts;

static void tts_frames(const Phon *p, uint32_t frames, uint32_t voiced, uint32_t noise, uint32_t color)
{
    int32_t tf[3], ta[3], tn = (int32_t)noise * 16;
    tf[0] = p->f1 * 16; tf[1] = p->f2 * 16; tf[2] = p->f3 * 16;
    ta[0] = voiced ? (p->a12 >> 4) * 16 : 0; ta[1] = voiced ? (p->a12 & 15) * 16 : 0; ta[2] = voiced ? (p->a3n >> 4) * 16 : 0;
    while (frames--) {
        uint32_t st[3];
        for (uint32_t i = 0; i < 3; i++) {             /* glide towards this sound */
            ts.f[i] += (tf[i] - ts.f[i]) / 4;
            ts.a[i] += (ta[i] - ts.a[i]) / 2;
            st[i] = ((uint32_t)ts.f[i] * 8389u) >> 10;
        }
        ts.na += (tn - ts.na) / 2;
        ts.lift += ((ts.tlift - ts.lift) * 85) >> 8;
        {
            int32_t per = 62 + (int32_t)(ts.frames >> 4);    /* the voice falls slowly through the phrase */
            if (per > 80) per = 80;
            per -= ts.lift;
            per += (int32_t)((ts.lfsr >> 3) & 1u);           /* a little unevenness, as a real voice has */
            ts.period = (uint32_t)(per < 48 ? 48 : per);
        }
        ts.frames++;
        for (uint32_t n = 0; n < 40; n++) {
            int32_t env, s, w, c;
            if (++ts.gt >= ts.period) {
                ts.gt = 0;
                ts.ph[0] = ts.ph[1] = ts.ph[2] = 0;
            }
            env = 255 - (int32_t)ts.gt * 3;
            if (env < 40) env = 40;
            s = ts.a[0] * tts_sin[(ts.ph[0] >> 8) & 255] + ts.a[1] * tts_sin[(ts.ph[1] >> 8) & 255] + ts.a[2] * tts_sin[(ts.ph[2] >> 8) & 255];
            ts.ph[0] += st[0]; ts.ph[1] += st[1]; ts.ph[2] += st[2];
            s = ((s >> 6) * env) >> 11;
            ts.lfsr = (ts.lfsr >> 1) ^ ((0u - (ts.lfsr & 1u)) & 0xB400u);
            w = (ts.lfsr & 1u) ? 40 : -40;
            c = color == K_HISS_S ? w - ts.w1 : color == K_HISS_SH ? w - ts.w2 : color == K_HISS_LOW ? (w + ts.w1) : w;
            ts.w2 = ts.w1;
            ts.w1 = w;
            s += (c * ts.na) >> 8;
            tts_out(s > 127 ? 127 : s < -127 ? -127 : s);
        }
    }
}

static void tts_phon(char code)
{
    const Phon *p = 0;
#ifdef TTS_TRACE
    putchar(code);
#endif
    for (uint32_t i = 0; i < NPHON; i++)
        if (phons[i].code == code)
            p = &phons[i];
    if (!p)
        return;
    if (p->kind & K_SILENT) {
        tts_frames(p, p->dur, 0, 0, 0);
        if (code == ',') {
            ts.frames = 0;
            ts.tlift = 0;
        }
    } else if (p->kind & K_STOP) {
        tts_frames(p, p->dur, 0, 0, 0);                                    /* closed */
        tts_frames(p, 3, 0, p->a3n & 15u, p->kind & K_HISSMASK);           /* burst */
        if (!(p->kind & K_VOICED))
            tts_frames(p, 5, 0, 3, 0);                                     /* breath after p, t, k */
    } else {
        uint32_t d = p->dur + (p->dur >> 1);
        if ((p->a12 & 0xF0u) >= 0xF0u) {          /* a vowel: the first in a word is lifted and a bit longer */
            if (ts.stress) {
                ts.tlift = 9;
                d += p->dur >> 2;
                ts.stress = 0;
            } else
                ts.tlift = ts.question ? ts.tlift + 4 : 0;
        } else if (!ts.question)
            ts.tlift = ts.tlift > 2 ? ts.tlift - 2 : 0;
        tts_frames(p, d, p->kind & K_VOICED, p->a3n & 15u, p->kind & K_HISSMASK);
    }
}

/* ---- text to phonemes ---- */
/* word=phonemes, separated by '|' */
static const char tts_words[] =
    "THE=D^|A=^|TO=tu|DO=du|OF=^v|YOU=yu|YOUR=yOr|ARE=Ar|WAS=w^z|WERE=wR|HAVE=hav|HAS=haz|IS=Iz|HIS=hIz|AS=az|"
    "I=Ai|HI=hAi|WHAT=w^t|WHO=hu|THEY=Dei|THEIR=Der|THERE=Der|WHERE=wer|THIS=DIs|THAT=Dat|THEN=Den|THEM=Dem|"
    "THAN=Dan|WITH=wIT|ONE=w^n|TWO=tu|FOUR=fOr|EIGHT=eit|COME=k^m|SOME=s^m|DONE=d^n|GONE=gOn|SAID=sed|"
    "OK=Oukei|OKAY=Oukei|HEY=hei|GET=get|GIVE=gIv|GOOD=gUd|LOOK=lUk|BOOK=bUk|PUT=pUt|COULD=kUd|WOULD=wUd|"
    "SHOULD=SUd|ANY=eni|MANY=meni|BEEN=bIn|DOES=d^z|RADIO=reidiOu|OVER=OuvR|COPY=kApi|ROGER=rAJR|HERE=hir|"
    "NOW=nAu|HOW=hAu|KNOW=nOu|ME=mi|WE=wi|HE=hi|BE=bi|SHE=Si|CALL=kOl|HELLO=helOu|WANT=wAnt|LOVE=l^v|"
    "WATER=wOtR|WORK=wRk|WORD=wRd|TEST=test|PING=pIN|UP=^p|US=^s|OUT=Aut|ABOUT=^bAut|OUR=AuR|GREAT=greit|"
    "READY=redi|LATER=leitR|TODAY=tudei|MOVE=muv|SURE=SUr|ONLY=Ounli|VERY=veri|PEOPLE=pip^l|BECAUSE=bIkOz|"
    "0=zIrOu|1=w^n|2=tu|3=Tri|4=fOr|5=fAiv|6=sIks|7=sev^n|8=eit|9=nAin|";
/* how each letter is named, A to Z */
static const char tts_names[] = "ei|bi|si|di|i|ef|Ji|eiC|Ai|Jei|kei|el|em|en|Ou|pi|kyu|Ar|es|ti|yu|vi|d^b^lyu|eks|wAi|zi|";
/* letter groups, longest first where they share a start; '$' = only at the end of a word, '^' = only at the start */
static const char tts_rules[] =
    "TION=S^n|SION=Z^n|OUGH=O|AUGH=O|EIGH=ei|OULD=Ud|IGH=Ai|TCH=C|DGE=J|ALL=Ol|ALK=Ok|OLD=Ould|ING$=IN|IND$=Aind|"
    "ILD$=Aild|^KN=n|^WR=r|NG=N|NK=Nk|TH=T|SH=S|CH=C|PH=f|WH=w|CK=k|QU=kw|GH=|EE=i|EA=i|OO=u|OU=Au|OW$=Ou|OW=Au|"
    "AI=ei|AY=ei|OA=Ou|OI=Oi|OY=Oi|AU=O|AW=O|EW=yu|IE=i|EY=i|UE=u|AR=Ar|OR=Or|ER=R|IR=R|UR=R|ED$=d|ES$=z|LE$=^l|"
    "BB=b|CC=k|DD=d|FF=f|GG=g|LL=l|MM=m|NN=n|PP=p|RR=r|SS=s|TT=t|ZZ=z|"
    "A$=^|O$=Ou|A=a|B=b|D=d|E=e|F=f|H=h|I=I|J=J|K=k|L=l|M=m|N=n|O=A|P=p|Q=k|R=r|S=s|T=t|U=^|V=v|W=w|X=ks|Z=z|";

static void tts_emit(const char *p)                    /* phoneme letters up to '|'; C and J are two sounds each */
{
    for (; *p && *p != '|'; p++) {
        if (*p == 'C') { tts_phon('t'); tts_frames(&phons[18], 12, 0, 12, K_HISS_SH); }
        else if (*p == 'J') { tts_phon('d'); tts_frames(&phons[23], 10, 1, 8, K_HISS_SH); }
        else tts_phon(*p);
    }
}

static uint32_t tts_vowel(char c)
{
    return c == 'A' || c == 'E' || c == 'I' || c == 'O' || c == 'U' || c == 'Y';
}

/* Finds key (n characters) in a "key=value|" table; returns the value or 0. */
static const char *tts_find(const char *tab, const char *key, uint32_t n)
{
    while (*tab) {
        uint32_t i = 0;
        while (i < n && tab[i] == key[i])
            i++;
        if (i == n && tab[n] == '=')
            return tab + n + 1;
        while (*tab && *tab != '|')
            tab++;
        if (*tab)
            tab++;
    }
    return 0;
}

static void tts_word(const char *w, uint32_t n, uint32_t spell)
{
    ts.stress = 1;
    const char *v = tts_find(tts_words, w, n);
    uint32_t vowels = 0, i;
    if (v && !spell) {
        tts_emit(v);
        return;
    }
    for (i = 0; i < n; i++)
        vowels += tts_vowel(w[i]);
    if (spell || !vowels || n == 1 || (w[0] >= '0' && w[0] <= '9')) {       /* no vowel, or a number: say each character */
        for (i = 0; i < n; i++) {
            if (w[i] >= 'A' && w[i] <= 'Z') {
                const char *p = tts_names;
                for (uint32_t k = (uint32_t)(w[i] - 'A'); k; p++)
                    if (*p == '|')
                        k--;
                tts_emit(p);
            } else if ((v = tts_find(tts_words, w + i, 1)))
                tts_emit(v);
            tts_frames(&phons[32], 6, 0, 0, 0);
        }
        return;
    }
    for (i = 0; i < n;) {
        char c = w[i];
        const char *r;
        uint32_t last = n - 1u, done = 0;
        /* vowel, one consonant, E at the end: the vowel says its name and the E is silent */
        if (i + 2u == last && w[last] == 'E' && tts_vowel(c) && c != 'Y' && !tts_vowel(w[i + 1]) && (i == 0 || !tts_vowel(w[i - 1]))) {
            tts_emit(c == 'A' ? "ei" : c == 'E' ? "i" : c == 'I' ? "Ai" : c == 'O' ? "Ou" : "yu");
            i++;
            continue;
        }
        if (c == 'E' && i == last && i) {                          /* a last E is silent unless it is the only vowel */
            if (vowels == 1) tts_emit("i");
            i++;
            continue;
        }
        if (c == 'Y') {
            tts_emit(i == 0 ? "y" : i == last ? (vowels == 1 ? "Ai" : "i") : "I");
            i++;
            continue;
        }
        if ((c == 'C' || c == 'G') && i < last && (w[i + 1] == 'E' || w[i + 1] == 'I' || w[i + 1] == 'Y') && !(c == 'C' && w[i + 1] == 'K')) {
            tts_emit(c == 'C' ? "s" : "J");
            i++;
            continue;
        }
        if (c == 'C' || c == 'G') {
            if (!(i < last && (w[i + 1] == 'H' || w[i + 1] == 'K' || (c == 'C' && w[i + 1] == 'C') || (c == 'G' && w[i + 1] == 'G')))) {
                tts_emit(c == 'C' ? "k" : "g");
                i++;
                continue;
            }
        }
        if (c == 'S' && i == last && i && w[i - 1] != 'S' && w[i - 1] != 'T' && w[i - 1] != 'K' && w[i - 1] != 'P' && w[i - 1] != 'F') {
            tts_emit("z");
            i++;
            continue;
        }
        for (r = tts_rules; *r && !done;) {
            uint32_t start = *r == '^', k = 0;
            const char *q = r + start;
            while (q[k] != '=' && q[k] != '$' && i + k < n && q[k] == w[i + k])
                k++;
            if (k && (q[k] == '=' || (q[k] == '$' && i + k == n)) && (!start || i == 0) && (q[k] != '$' || i + k == n)) {
                tts_emit(q + k + (q[k] == '$' ? 2 : 1));
                i += k;
                done = 1;
            }
            while (*r && *r != '|')
                r++;
            if (*r)
                r++;
        }
        if (!done)
            i++;
    }
}

/* Speak n characters of text (letters in either case, digits, spaces, punctuation). */
static void tts_say(const char *s, uint32_t n)
{
    char w[16];
    uint32_t k = 0, mixed = 0;
    ts.frames = 0;
    ts.lfsr = 0xACE1u;
    ts.f[0] = 500; ts.f[1] = 1500; ts.f[2] = 2500;
    ts.a[0] = ts.a[1] = ts.a[2] = ts.na = 0;
    ts.lift = ts.tlift = 0;
    ts.question = 0;
    for (uint32_t i = 0; i < n; i++)
        if (s[i] == '?')
            ts.question = 1;
    for (uint32_t i = 0; i <= n; i++) {
        char c = i < n ? s[i] : ' ';
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 32);
        if (((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) && k < 15u) {
            if (k && ((w[k - 1] <= '9') != (c <= '9'))) {          /* letters and digits are separate words */
                tts_word(w, k, 1);
                k = 0;
                mixed = 1;
            }
            w[k++] = c;
            continue;
        }
        if (k) {
            tts_word(w, k, mixed);
            k = 0;
        }
        mixed = 0;
        tts_phon(c == ' ' || c == '-' || c == '/' ? ' ' : ',');
    }
    tts_frames(&phons[32], 8, 0, 0, 0);
}

/* The sound goes out the way the factory's voice prompts did (set-up at 0x0800CD40, start at 0x0800CEB0):
   timer 1 channel 4 on PA11 as a 48 kHz pulse train of 2000 steps, a new width every sixth pulse = 8000
   samples a second; the radio chip is switched off meanwhile (register 0x30 = 0) and the speaker amplifier on.
   Not yet heard on the radio. */
#define TIM1_BASE 0x40012C00u
static uint32_t tts_dead;
static void tts_out(int32_t s)
{
    uint32_t n = 0;
    if (tts_dead)                                  /* the timer never ticked: give up quietly, no freeze */
        return;
    while (!(R32(TIM1_BASE + 0x10) & 1u))
        if (++n > 20000u) {
            tts_dead = 1;
            return;
        }
    R32(TIM1_BASE + 0x10) = 0;
    R32(TIM1_BASE + 0x40) = (uint32_t)(1000 + s * 7);
}

static void vc_check(void);
static void vc_report(void);
static void vc_say(const char *s, uint32_t n);
static void spk_begin(uint32_t arr, uint32_t mid)
{
    R32(0x40021018u) |= 1u << 11;                                 /* timer 1 clock */
    R32(0x4002100Cu) |= 1u << 11;                                 /* and a clean reset of it */
    R32(0x4002100Cu) &= ~(1u << 11);
    R32(GPIOA + 0x24) = (R32(GPIOA + 0x24) & ~(0xFu << 12)) | (2u << 12);
    R32(GPIOA + 0x00) = (R32(GPIOA + 0x00) & ~(3u << 22)) | (2u << 22);
    R32(TIM1_BASE + 0x28) = 0;
    R32(TIM1_BASE + 0x2C) = arr;
    R32(TIM1_BASE + 0x30) = 5;
    R32(TIM1_BASE + 0x1C) = 0x6800;                               /* channel 4: pulse width mode, buffered */
    R32(TIM1_BASE + 0x20) = 1u << 12;
    R32(TIM1_BASE + 0x44) = 1u << 15;
    R32(TIM1_BASE + 0x40) = mid;
    R32(TIM1_BASE + 0x14) = 1;
    R32(TIM1_BASE + 0x10) = 0;
    R32(TIM1_BASE + 0x00) = 0x81;
    R32(GPIOC + BSRR) = SPK;
    delay_ms(30);
}

static void boot_note(uint32_t hz, uint32_t ms);
static void stu_play(const uint16_t *nt, uint32_t n, uint32_t off, uint32_t own)   /* a tune: the built-in notes, or Studio's own */
{
    if (own) {
        n = own;
        nt = xr(STU_BASE + off, n * 4u, 0);        /* up to 16 notes of 4 bytes: buffers 0 and 1 */
    }
    for (uint32_t i = 0; i < n; i++)
        boot_note(nt[i * 2u] < 5000u ? nt[i * 2u] : 0, nt[i * 2u + 1u] < 1500u ? nt[i * 2u + 1u] : 1500u);
}
static void msg_chime(void)                        /* new-message sound: two quick rising notes, twice */
{
    static const uint16_t nt[6][2] = { { 1319, 90 }, { 0, 30 }, { 1760, 140 }, { 0, 120 }, { 1319, 90 }, { 1760, 140 } };
    if (is_open)
        squelch(0);
    rf_write(0x30, 0x0000);
    spk_begin(1999u, 1000u);
    tts_dead = 0;
    stu_play(nt[0], 6, 0xB8, stu_nc);
    R32(GPIOC + BRR) = SPK;
    R32(TIM1_BASE + 0x00) = 0;
    R32(TIM1_BASE + 0x44) = 0;
    R32(GPIOA + 0x00) = R32(GPIOA + 0x00) & ~(3u << 22);
    rf_tune();
}

static void speak(const char *s, uint32_t n)
{
    if (is_open)
        squelch(0);
    rf_write(0x30, 0x0000);
    spk_begin(1999u, 1000u);
    tts_dead = 0;
    tts_say(s, n);
    R32(GPIOC + BRR) = SPK;
    R32(TIM1_BASE + 0x00) = 0;
    R32(TIM1_BASE + 0x44) = 0;
    R32(GPIOA + 0x00) = R32(GPIOA + 0x00) & ~(3u << 22);          /* PA11 back to an input */
    rf_tune();
}


/* ---- the second memory chip (serial flash) --------------------------------------------------------
   As the factory firmware uses it: SPI1 on PA5 (clock), PA6 (data in), PA7 (data out), chip select PA8,
   standard commands (03 read, 9F identity, 05/35/15 status). The factory keeps per-radio calibration
   around 0xA000 and its voice prompts from about 0x130000. This part only READS the chip. */
#define SPI1_BASE 0x40013000u
static uint32_t xf_ok;
static void xf_cs(uint32_t on);
static uint32_t xf_byte(uint32_t b);
__attribute__((unused)) static void xf_init(void)
{
    R32(0x40021018u) |= 1u << 12;                                 /* SPI1 clock */
    R32(GPIOA + BSRR) = (1u << 8) | (1u << 15);                    /* chip select high (idle); PA15 high as the factory sets it */
    R32(GPIOA + 0x00) = (R32(GPIOA + 0x00) & ~((0xFFu << 10) | (3u << 30))) | (0x2Au << 10) | (1u << 16) | (1u << 30);  /* PA5-7 alternate, PA8 and PA15 outputs */
    R32(GPIOA + 0x20) &= ~(0xFFFu << 20);                          /* PA5-7: alternate function 0 */
    R32(GPIOA + 0x08) |= (0xFFu << 10) | (3u << 30);               /* fast edges on PA5-8 and PA15, as the factory sets */
    R32(GPIOA + 0x0C) = (R32(GPIOA + 0x0C) & ~(0x3Fu << 10)) | (0x15u << 10);   /* pull-ups on PA5-7 */
    R32(SPI1_BASE + 0x00) = 0;
    R32(SPI1_BASE + 0x04) = (7u << 8) | (1u << 12);                /* 8-bit frames, receive flag at 8 bits */
    R32(SPI1_BASE + 0x00) = (1u << 9) | (1u << 8) | (5u << 3) | (1u << 2) | 3u;   /* soft select, /64 (the speed proven on this radio), master, mode 3 */
    R32(SPI1_BASE + 0x00) |= 1u << 6;
    xf_ok = 1;
    delay_ms(2);
    xf_cs(1);                                     /* wake it, in case it was left asleep */
    xf_byte(0xAB);
    xf_cs(0);
    delay_ms(1);
}

static uint32_t xf_dead;
static uint32_t xf_byte(uint32_t b)
{
    uint32_t n = 0;
    if (xf_dead)
        return 0xFFu;
    while (!(R32(SPI1_BASE + 0x08) & 2u))
        if (++n > 3000u) {
            xf_dead = 1;
            return 0xFFu;
        }
    *(volatile uint8_t *)(SPI1_BASE + 0x0C) = (uint8_t)b;
    n = 0;
    while (!(R32(SPI1_BASE + 0x08) & 1u))
        if (++n > 3000u) {
            xf_dead = 1;
            return 0xFFu;
        }
    return *(volatile uint8_t *)(SPI1_BASE + 0x0C);
}

static void xf_cs(uint32_t on)
{
    for (volatile uint32_t d = 0; d < 20u; d++)
        ;
    R32(GPIOA + (on ? BRR : BSRR)) = 1u << 8;
    for (volatile uint32_t d = 0; d < 20u; d++)
        ;
}

static void xf_read(uint32_t addr, uint8_t *to, uint32_t n)
{
    xf_cs(1);
    xf_byte(0x03);
    xf_byte(addr >> 16);
    xf_byte(addr >> 8);
    xf_byte(addr);
    while (n--)
        *to++ = (uint8_t)xf_byte(0xA5);
    xf_cs(0);
}

static uint32_t xf_id(void)
{
    uint32_t id;
    xf_cs(1);
    xf_byte(0x9F);
    id = xf_byte(0xA5) << 16;
    id |= xf_byte(0xA5) << 8;
    id |= xf_byte(0xA5);
    xf_cs(0);
    return id;
}

static uint32_t xf_bb_id(void)
{
    uint32_t id = 0, moder = R32(GPIOA + 0x00);
    R32(GPIOA + BSRR) = (1u << 5) | (1u << 7);
    R32(GPIOA + 0x00) = (moder & ~(0x3Fu << 10)) | (0x11u << 10);  /* PA5, PA7 outputs; PA6 input */
    xf_cs(1);
    for (uint32_t i = 0; i < 32; i++) {
        uint32_t out = i < 8 ? (0x9Fu >> (7 - i)) & 1u : 1u;
        R32(GPIOA + BRR) = 1u << 5;                                /* clock low: change the output */
        R32(GPIOA + (out ? BSRR : BRR)) = 1u << 7;
        for (volatile uint32_t d = 0; d < 30u; d++)
            ;
        R32(GPIOA + BSRR) = 1u << 5;                               /* clock high: read */
        for (volatile uint32_t d = 0; d < 30u; d++)
            ;
        if (i >= 8)
            id = (id << 1) | ((R32(GPIOA + 0x10) >> 6) & 1u);
    }
    xf_cs(0);
    R32(GPIOA + 0x00) = moder;
    return id;
}


/* Whole-chip backup over the cable: lines "#xd AAAAAA <base64 of 96 bytes> CCCC" (CRC16/XMODEM of the
   96 bytes), then "#xd end SIZE". About four minutes for 2 MB. Reads only. */
static uint16_t crc16x(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0;
    while (n--) {
        c ^= (uint32_t)*p++ << 8;
        for (uint32_t i = 0; i < 8; i++)
            c = (c & 0x8000u) ? ((c << 1) ^ 0x1021u) : (c << 1);
    }
    return (uint16_t)c;
}

__attribute__((unused)) static void xf_backup(void)
{
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint8_t b[96];
    uint32_t size = 1u << (xf_id() & 0x1Fu), r;
    if (size < 0x10000u || size > 0x1000000u)
        size = 0x200000u;
    tool_bar("MEMORY BACKUP");
    hint(6, 120, "Sending the memory chip");
    hint(6, 137, "over the cable. Keep the");
    hint(6, 154, "loader page open. ~4 min.");
    for (uint32_t a = 0; a < size; a += 96u) {
        uint32_t n = size - a < 96u ? size - a : 96u;
        xf_read(a, b, n);
        puts_("#xd ");
        put_hex(a, 6);
        put(' ');
        for (uint32_t i = 0; i < n; i += 3) {
            uint32_t v = (uint32_t)b[i] << 16 | (i + 1 < n ? (uint32_t)b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
            put(b64[v >> 18]);
            put(b64[(v >> 12) & 63u]);
            put(i + 1 < n ? b64[(v >> 6) & 63u] : '=');
            put(i + 2 < n ? b64[v & 63u] : '=');
        }
        put(' ');
        put_hex(crc16x(b, n), 4);
        eol();
        if ((a & 0x7FFFu) == 0) {                  /* progress bar */
            lcd_rect(10, 200, 220, 16, C_SEG);
            lcd_rect(10, 200, udiv((a >> 10) * 220u, size >> 10, &r), 16, C_GREEN);
        }
    }
    puts_("#xd end ");
    put_hex(size, 6);
    eol();
    lcd_rect(10, 200, 220, 16, C_GREEN);
    hint(6, 230, "Done. Press back.");
}

/* Boot report over the cable: identity, status, and the first bytes at the places the factory used. */
__attribute__((unused)) static void xf_report(void)
{
    static const uint32_t at[6] = { 0x000000, 0x00A000, 0x00A020, 0x130000, 0x130100, 0x200000 };
    uint8_t b[16];
    puts_("#xf id=");
    put_hex(xf_id(), 6);
    puts_(" bb=");
    put_hex(xf_bb_id(), 6);
    puts_(" sr=");
    put_hex(R32(SPI1_BASE + 0x08), 4);
    puts_(" cr1=");
    put_hex(R32(SPI1_BASE + 0x00), 4);
    puts_(" pa=");
    put_hex(R32(GPIOA + 0x10), 4);
    puts_(" moder=");
    put_hex(R32(GPIOA + 0x00), 8);
    eol();
    for (uint32_t i = 0; i < 6; i++) {
        xf_read(at[i], b, 16);
        puts_("#xf ");
        put_hex(at[i], 6);
        put('=');
        for (uint32_t k = 0; k < 16; k++)
            put_hex(b[k], 2);
        eol();
    }
}


/* ---- recorded voice in the memory chip --------------------------------------------------------------
   Index at VC_INDEX: "UVV1", count (u32), sample rate (u32), 0; then count entries of 20 bytes sorted by
   key: key[12] (zero padded; words in lower case, "LA".."LZ" letters, "D0".."D9" digits), address (u32),
   number of samples (u32). Sounds are IMA ADPCM, 4 bits a sample, low nibble first, starting from 0. */
#define VC_INDEX 0x167000u
static const uint16_t ima_step[89] = { 7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767 };
static const int8_t ima_idx[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

__attribute__((unused)) static void vc_check(void)
{
    uint8_t h[12];
    uint32_t r, rate;
    vc_n = 0;
    if (!xf_ok)
        return;
    xf_read(VC_INDEX, h, 12);
    rate = h[8] | (uint32_t)h[9] << 8 | (uint32_t)h[10] << 16;
    if (h[0] == 'U' && h[1] == 'V' && h[2] == 'V' && h[3] == '1' && rate >= 4000u && rate <= 16000u) {
        vc_n = h[4] | (uint32_t)h[5] << 8;
        vc_arr = udiv(16000000u, rate, &r) - 1u;    /* timer: 96 MHz / (arr + 1) / 6 updates */
    }
}

__attribute__((unused)) static uint32_t vc_find(const char *key, uint32_t *addr, uint32_t *ns)
{
    uint32_t lo = 0, hi = vc_n;
    uint8_t e[20];
    while (lo < hi) {
        uint32_t mid = (lo + hi) >> 1;
        int32_t c = 0;
        xf_read(VC_INDEX + 16u + mid * 20u, e, 20);
        for (uint32_t i = 0; i < 12 && !c; i++) {
            c = (int32_t)(uint8_t)key[i] - (int32_t)e[i];
            if (!key[i] && !e[i])
                break;
        }
        if (!c) {
            *addr = e[12] | (uint32_t)e[13] << 8 | (uint32_t)e[14] << 16 | (uint32_t)e[15] << 24;
            *ns = e[16] | (uint32_t)e[17] << 8 | (uint32_t)e[18] << 16;
            return 1;
        }
        if (c < 0)
            hi = mid;
        else
            lo = mid + 1u;
    }
    return 0;
}

__attribute__((unused)) static void vc_sample(int32_t v)
{
    uint32_t n = 0;
    if (tts_dead)
        return;
    while (!(R32(TIM1_BASE + 0x10) & 1u))
        if (++n > 20000u) {
            tts_dead = 1;
            return;
        }
    R32(TIM1_BASE + 0x10) = 0;
    R32(TIM1_BASE + 0x40) = (vc_arr >> 1) + (uint32_t)((v * (int32_t)(vc_arr * 15u >> 5)) >> 15);
}

__attribute__((unused)) static void vc_gap(uint32_t ms)
{
    for (uint32_t i = ms * 6u; i; i--)           /* about 6.5 samples a millisecond */
        vc_sample(0);
}

__attribute__((unused)) static void vc_play(uint32_t addr, uint32_t ns)
{
    int32_t pred = 0, idx = 0;
    uint32_t b = 0;
    xf_cs(1);
    xf_byte(0x03);
    xf_byte(addr >> 16);
    xf_byte(addr >> 8);
    xf_byte(addr);
    for (uint32_t i = 0; i < ns && !tts_dead; i++) {
        uint32_t code, step;
        int32_t dq;
        if (!(i & 1u))
            b = xf_byte(0xA5);
        code = (i & 1u) ? b >> 4 : b & 15u;
        step = ima_step[idx];
        dq = (int32_t)(step >> 3);
        if (code & 4u) dq += (int32_t)step;
        if (code & 2u) dq += (int32_t)(step >> 1);
        if (code & 1u) dq += (int32_t)(step >> 2);
        pred += (code & 8u) ? -dq : dq;
        if (pred > 32767) pred = 32767;
        if (pred < -32768) pred = -32768;
        idx += ima_idx[code & 7u];
        if (idx < 0) idx = 0;
        if (idx > 88) idx = 88;
        vc_sample(pred);
    }
    xf_cs(0);
}

/* Say text with the recorded voice: known words whole, anything else letter by letter. */
__attribute__((unused)) static void vc_say(const char *s, uint32_t n)
{
    char w[13];
    uint32_t k = 0, addr, ns;
    for (uint32_t i = 0; i <= n && !tts_dead; i++) {
        char c = i < n ? s[i] : ' ';
        if (c >= 'A' && c <= 'Z')
            c = (char)(c + 32);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            if (k < 12u)
                w[k++] = c;
            continue;
        }
        if (k) {
            w[k] = 0;
            for (uint32_t j = k + 1u; j < 13u; j++)
                w[j] = 0;
            if (vc_find(w, &addr, &ns)) {
                vc_play(addr, ns);
                vc_gap(45);
            } else {
                for (uint32_t j = 0; j < k; j++) {
                    char key[13];
                    for (uint32_t z = 2; z < 13u; z++)
                        key[z] = 0;
                    key[0] = w[j] <= '9' ? 'D' : 'L';
                    key[1] = w[j] <= '9' ? w[j] : (char)(w[j] - 32);
                    if (vc_find(key, &addr, &ns)) {
                        vc_play(addr, ns);
                        vc_gap(30);
                    }
                }
                vc_gap(40);
            }
            k = 0;
        }
        if (c == '.' || c == ',' || c == '?' || c == '!')
            vc_gap(220);
    }
}



/* Start-up report of the voice in the chip: lookups of a few words, and a check value of each area. */
__attribute__((unused)) static void vc_report(void)
{
    static const char *const tw[5] = { "hello", "the", "zero", "LA", "D5" };
    static const uint32_t area[1][2] = { { 0x167000u, 0x16AF58u } };
    uint8_t b[64];
    char key[13];
    uint32_t addr, ns;
    puts_("#vc n=");
    put_hex(vc_n, 4);
    for (uint32_t i = 0; i < 5; i++) {
        uint32_t j = 0;
        for (; tw[i][j]; j++) key[j] = tw[i][j];
        for (; j < 13u; j++) key[j] = 0;
        put(' ');
        puts_(tw[i]);
        put('=');
        put_hex(vc_find(key, &addr, &ns) ? addr : 0xFFFFFFu, 6);
    }
    eol();
    for (uint32_t i = 0; i < 1; i++) {
        uint32_t c = 0;
        for (uint32_t a = area[i][0]; a < area[i][1]; a += 64u) {
            uint32_t m = area[i][1] - a < 64u ? area[i][1] - a : 64u;
            xf_read(a, b, m);
            for (uint32_t k = 0; k < m; k++) {
                c ^= (uint32_t)b[k] << 8;
                for (uint32_t q = 0; q < 8; q++)
                    c = (c & 0x8000u) ? ((c << 1) ^ 0x1021u) : (c << 1);
            }
        }
        puts_("#vc area ");
        put_hex(area[i][0], 6);
        put('=');
        put_hex(c & 0xFFFFu, 4);
        eol();
    }
}

/* ---- loading the voice into the memory chip, from the voice page over the cable ----------------------
   The page sends frames  5A A5 cmd addr(3) len(2) data crc(2)  (CRC16/XMODEM over cmd..data); the radio
   answers 06 (done) or 15 + a reason. Commands: H hello (answer 06 + identity + status), E erase the 4 KB
   sector at addr, W write up to 256 bytes inside one page (then read back and compared), Q finished.
   Only the free areas listed below can be erased or written: the radio's own data is never touched. */
static uint32_t vc_allowed(uint32_t a, uint32_t n)   /* 8.5: the lists, Studio and the boot picture; nothing else */
{
    return a >= PIC_BASE && a + n <= 0x200000u;
}

static uint32_t xf_status(void)
{
    uint32_t v;
    xf_cs(1);
    xf_byte(0x05);
    v = xf_byte(0xA5);
    xf_cs(0);
    return v;
}

static uint32_t xf_wait(uint32_t ms)
{
    for (uint32_t t = 0; t < ms * 10u; t++) {
        if (!(xf_status() & 1u))
            return 1;
        for (volatile uint32_t d = 0; d < 800u; d++)
            ;
    }
    return 0;
}

static void xf_wren(void)
{
    xf_cs(1);
    xf_byte(0x06);
    xf_cs(0);
}

static int32_t ser_get(uint32_t ms)
{
    for (uint32_t t = 0; t < ms * 4000u; t++) {
        uint32_t st = U_ISR;
        if (st & 0x08u)
            U_ICR = 0x08u;                         /* overrun: clear and carry on (the frame check catches it) */
        if (st & 0x20u)
            return (int32_t)(U_RDR & 0xFFu);
    }
    return -1;
}

/* ---- 8.5: the link with wavexradio.com, by cable or Bluetooth ----------------------------------------
   Frames: 5A A5, a command letter, a 3-byte address, a 2-byte length, the data, CRC-16/XMODEM of command..data
   (address, length and CRC high byte first). The answer is 06 (then what was asked for) or 15 and a reason.
     H  hello: the memory chip's id (3 bytes) and status byte
     V  version: 8, 5, what this build can do (bit 0 read, bit 1 Studio), the number of channels (2 bytes), 2 spare
     R  read: the data is the count (2 bytes, 1 to 256); address below 200000 = the memory chip, 801000 to 81FFFF =
        the program and its saved pages; answer: the bytes, then their CRC
     E  erase the 4 KB sector at the address      W  write up to 256 bytes within one page, read back and compared
     T  choose the colour theme (data: 0 to 5)    Q  finish: the radio restarts if anything was changed
   Only 180000 to 1FFFFF can be erased or written: the lists, Studio and the boot picture. Never the factory's
   calibration, never the heard log, never the program. */
#define SCR_SEC 0x1EE000u
#define JRN_SEC 0x1EF000u
#define XPG ((uint8_t *)0x20003600u)               /* a page of the chip, in the spare memory */
static uint32_t xw_erase(uint32_t a)               /* wipe the 4 KB sector at a */
{
    if (a < PIC_BASE || a >= 0x200000u)            /* never below the free area, whoever asks */
        return 0;
    xf_wren();
    xf_cs(1); xf_byte(0x20); xf_byte(a >> 16); xf_byte(a >> 8); xf_byte(a); xf_cs(0);
    return xf_wait(600);
}
static uint32_t xw_page(uint32_t a, const uint8_t *d, uint32_t n)   /* up to 256 bytes within one page */
{
    if (a < PIC_BASE || a + n > 0x200000u)
        return 0;
    xf_wren();
    xf_cs(1); xf_byte(0x02); xf_byte(a >> 16); xf_byte(a >> 8); xf_byte(a);
    while (n--)
        xf_byte(*d++);
    xf_cs(0);
    return xf_wait(20);
}
static uint8_t lk_bt;
static int32_t lk_get(uint32_t ms)
{
    if (!lk_bt)
        return ser_get(ms);
    for (uint32_t t = 0; t < ms * 32000u; t++)      /* Bluetooth: the interrupt collects the bytes; they come in bursts */
        if (bq_r != bq_w) {
            uint32_t c = bq[bq_r & 255u];
            bq_r++;
            return (int32_t)c;
        }
    return -1;
}
static uint32_t lk_run(uint32_t how)                /* 0: from Tools, by cable; 1: by Bluetooth; 2: the website knocked on the cable */
{
    uint8_t *buf = (uint8_t *)0x20003400u;          /* spare memory (the update routine's page buffer) */
    uint32_t moved = 0, frames = 0, r, idle = 0, dirty = 0;
    lk_bt = how == 1u;
    xf_wake();
    tool_bar("WAVEX LINK");
    if (how) {
        hint(6, 60, "Linked with wavexradio.com.");
        hint(6, 77, "Do not switch off.");
    } else {
        hint(6, 60, "Open wavexradio.com/radio");
        hint(6, 77, "and click Connect.");
        hint(6, 94, "Keep the cable plugged in.");
    }
    hint(6, 290, "back: stop");
    if (!lk_bt) {
        R32(GPIOA + 0x24) = (R32(GPIOA + 0x24) & ~(0xFu << 8)) | (1u << 8);    /* PA10: the cable's data in */
        R32(GPIOA + 0x00) = (R32(GPIOA + 0x00) & ~(3u << 20)) | (2u << 20);
        R32(0x40013800u) |= 1u << 2;                                     /* receiver on */
        U_ICR = 0x0Fu;
    }
    for (;;) {
        int32_t c = lk_get(16);
        uint32_t cmd, addr, len, crc, ok = 0, why = 'F';
        if (c < 0) {                               /* quiet: look at the keys now and then (a frame that starts meanwhile is lost) */
            if ((++idle & 15u) == 0 && scan() == K_BACK)
                break;
            if (how == 2u && !frames && idle > 240u)      /* a knock, and then nothing */
                break;
            continue;
        }
        if (c != 0x5A || lk_get(50) != 0xA5)
            continue;
        for (len = 0; len < 6; len++) {
            c = lk_get(50);
            if (c < 0) break;
            buf[len] = (uint8_t)c;
        }
        if (len < 6)
            continue;
        cmd = buf[0];
        addr = (uint32_t)buf[1] << 16 | (uint32_t)buf[2] << 8 | buf[3];
        len = (uint32_t)buf[4] << 8 | buf[5];
        if (len > 256u)
            continue;
        for (r = 0; r < len + 2u; r++) {
            c = lk_get(50);
            if (c < 0) break;
            buf[6 + r] = (uint8_t)c;
        }
        if (r < len + 2u)
            continue;
        crc = (uint32_t)buf[6 + len] << 8 | buf[7 + len];
        if (crc16x(buf, 6 + len) != crc) {
            put(0x15); put('C');
            continue;
        }
        if ((++frames & 31u) == 0) {
            ln_clear(21);
            ln_num(0, moved >> 10, 5, ' ');
            ln_str(6, "KB");
            text(&F_MED, 6, 140, ln, C_GREEN, C_BG);
        }
        if (cmd == 'H') {
            uint32_t id = xf_id();
            put(0x06); put(id >> 16); put(id >> 8); put(id); put(xf_status());
            continue;
        }
        if (cmd == 'V') {
            static const uint8_t v[5] = { 0x06, 8, 5, 3, 0 };
            for (r = 0; r < 4u; r++)
                put(v[r]);
            put(NCHAN); put(NCHAN >> 8); put(0); put(0);
            continue;
        }
        if (cmd == 'Q') {
            put(0x06);
            break;
        }
        if (cmd == 'R') {
            uint32_t n = (uint32_t)buf[6] << 8 | buf[7];
            if (len == 2u && n - 1u < 256u && (addr + n <= 0x200000u || (addr >= 0x801000u && addr + n <= 0x820000u))) {
                if (addr < 0x200000u)
                    xf_read(addr, buf + 8, n);
                else
                    for (r = 0; r < n; r++)
                        buf[8 + r] = *(const uint8_t *)(0x08000000u + (addr & 0x1FFFFu) + r);
                crc = crc16x(buf + 8, n);
                put(0x06);
                for (r = 0; r < n; r++)
                    put(buf[8 + r]);
                put(crc >> 8); put(crc);
                moved += n;
                continue;
            }
            why = 'A';
        } else if (cmd == 'T') {
            if (len == 1u && buf[6] <= 5u) {
                theme = buf[6];
                set_save();
                ok = dirty = 1;
            }
        } else if (cmd == 'E') {
            if ((addr & 0xFFFu) || !vc_allowed(addr, 4096u))
                why = 'A';
            else {
                ok = xw_erase(addr);
                why = 'T';
                dirty = 1;
            }
        } else if (cmd == 'W') {
            if (!len || ((addr & 0xFFu) + len) > 256u || !vc_allowed(addr, len))
                why = 'A';
            else {
                uint8_t back[32];
                ok = xw_page(addr, buf + 6, len);
                why = 'T';
                dirty = 1;
                for (r = 0; ok && r < len; r += 32u) {              /* read back and compare */
                    uint32_t n = len - r > 32u ? 32u : len - r;
                    xf_read(addr + r, back, n);
                    for (uint32_t i = 0; i < n; i++)
                        if (back[i] != buf[6 + r + i]) {
                            ok = 0;
                            why = 'V';
                        }
                }
                if (ok)
                    moved += len;
            }
        }
        if (ok)
            put(0x06);
        else {
            put(0x15);
            put(why);
        }
    }
    lk_ff = 0;
    hw_release();
    if (dirty) {                                    /* a fresh start reads the new lists, colours and picture */
        delay_ms(40);
        restart();
    }
    return frames;
}

/* ---- TEXT: short messages between radios with the radio chip's own data modem ----------------------
   Made to work with a TEXT app written for the Baofeng AR-5RM:
   the same modem registers (450 baud direct FM, 4-byte sync 30 72 57 6C), the same 32-byte packet
   (B5, sender, message number, part<<4 | parts, 25 characters, checksum from 0x5A, 55 55; all XORed
   with the same fixed sequence), and the same call and response: a message is repeated until the
   other radio confirms it, up to eight tries. Messages are kept only until the radio is switched off. */
#define T_CHARS 25u
#define T_MAX 50u
#define T_LOG 5u
#define T_F F0_SML
enum { TS_NONE, TS_GOT, TS_SENDING, TS_OK, TS_FAIL };
static struct { uint8_t st, len; char t[T_MAX]; } tlog[T_LOG];
static uint8_t t_comp[T_MAX], t_out[T_MAX], t_rx[32], t_join[T_MAX];
static uint16_t t_saved[10];
static const uint8_t t_regs[10] = { 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x70, 0x72, 0x2B };
__attribute__((unused)) static uint32_t t9_off;
static uint32_t t9_n, t9_pick, t9_start;   /* word prediction is on unless t9_off */
#define t9_on 0                               /* word prediction is switched off */
static uint32_t t_clen, t_tapkey, t_tapi, t_tapleft, t_now, t_me, t_nextid, t_outlen, t_outid, t_pending, t_tries,
    t_retry_at, t_lastbusy, t_reply_due, t_reply_at, t_reply_to, t_reply_id, t_rxact, t_rxi, t_join_act,
    t_join_from, t_join_id, t_join_total, t_join_have, t_join_at, t_has_last, t_last_from, t_last_id, t_outslot,
    t_can_tx, t_pings, t_note_left, t_armed, t_self, t_ntx, t_ndone, t_nsync, t_nok, t_nbad, t_say_due, t_say_slot;
#define tx_plain tx_plain_
static const char *t_note;
static const char t_taps[10][8] = { " 0", ".,?!-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };

/* Messages, iPhone style: received in grey on the left, sent in blue on the right, "Delivered" under the
   newest one sent, "Not Delivered" in red under any that failed. Newest at the bottom. */
#define TX_RECV 0x39E7u
#define TX_WAIT 0x4B5Fu
static void t_draw_msgs(void)
{
    int32_t y = 234;
    uint32_t last = T_LOG;
    if (in_menu != SCR_TEXT)                       /* listening in the background from home: no drawing */
        return;
    for (uint32_t i = 0; i < T_LOG; i++)
        if (tlog[i].st && tlog[i].st != TS_GOT)
            last = i;
    lcd_rect(0, 78, WIDTH, 158, C_BG);
    for (int32_t i = (int32_t)T_LOG - 1; i >= 0; i--) {
        uint32_t st = tlog[i].st, n = tlog[i].len, lines, w, h, x, bg;
        const char *cap = st == TS_FAIL ? "! Not Delivered" : (uint32_t)i == last ? (st == TS_OK ? "Delivered" : "Sending...") : 0;
        if (!st || !n)
            continue;
        if (cap) {
            y -= 16;
            if (y < 80)
                break;
            text(&F_S8, 228u - slen(cap) * 8u, (uint32_t)y, cap, st == TS_FAIL ? C_RED : C_DIM, C_BG);
        }
        lines = n > T_CHARS ? 2u : 1u;
        w = (n > T_CHARS ? T_CHARS : n) * 8u + 16u;
        h = lines * 17u + 10u;
        y -= (int32_t)h;
        if (y < 80)
            break;
        x = st == TS_GOT ? 10u : 230u - w;
        bg = st == TS_GOT ? TX_RECV : st == TS_SENDING ? TX_WAIT : C_BLUE;
        rbox(x, (uint32_t)y, w, h, bg);
        if (st == TS_GOT) lcd_rect(6, (uint32_t)y + h - 7u, 6, 5, bg);             /* the little tail */
        else lcd_rect(228, (uint32_t)y + h - 7u, 6, 5, bg);
        for (uint32_t row = 0; row < lines; row++) {
            uint32_t j = 0;
            ln_clear(26);
            for (; j < T_CHARS && row * T_CHARS + j < n; j++)
                ln[j] = tlog[i].t[row * T_CHARS + j];
            ln[j] = 0;                             /* no padding: the bubble is only as wide as the words */
            text(&T_F, x + 8u, (uint32_t)y + 5u + row * 17u, ln, C_TEXT, bg);
        }
        y -= 6;
    }
}

static void t_draw_comp(void)                      /* the typing pill and the round send button */
{
    uint32_t from = t_clen > 21u ? t_clen - 21u : 0, n = 0;
    if (in_menu != SCR_TEXT)
        return;
    rcard(8, 256, 192, 34, 0x4208u);
    rcard(9, 257, 190, 32, C_BG);
    if (!t_clen)
        text(&F_S8, 22, 264, "Text, or OK = position", 0x7BEFu, C_BG);
    else {
        ln_clear(24);
        for (uint32_t i = from; i < t_clen; i++)
            ln[n++] = (char)t_comp[i];
        ln[n++] = '_';
        ln[n] = 0;
        text(&T_F, 20, 264, ln, C_TEXT, C_BG);
    }
    half_disc(219, 273, 14, t_clen ? C_BLUE : 0x4208u, 1);
    for (uint32_t i = 0; i < 6u; i++)              /* the arrow */
        lcd_rect(219u - i, 265u + i, 2u * i + 1u, 1, C_TEXT);
    lcd_rect(218, 270, 3, 11, C_TEXT);
}

static void t_frame(void)                          /* header: back, the round picture with initials, the name */
{
    uint32_t c = mode == M_CH ? ch + 1u : chan_at(freq), k = 0, r, mhz;
    const char *nm = c ? CH(c - 1u).name : "VFO";
    char ini[3], b[24];
    lcd_clear();
    status_top(s_level());
    text(&F_MED, 6, 30, "<", C_BLUE, C_BG);
    half_disc(120, 40, 15, 0x6B6Du, 1);
    ini[0] = nm[0];
    ini[1] = ini[2] = 0;
    for (uint32_t i = 1; nm[i]; i++)
        if (nm[i] >= '0' && nm[i] <= '9') {
            ini[1] = nm[i];
            break;
        }
    if (!ini[1] && nm[1] && nm[1] != ' ')
        ini[1] = nm[1];
    text(&F_S8, ini[1] ? 112u : 116u, 32, ini, C_TEXT, 0x6B6Du);
    for (uint32_t i = 0; nm[i] && i < 10u; i++)
        b[k++] = nm[i];
    b[k++] = ' ';
    b[k++] = ' ';
    mhz = udiv(freq, 100000, &r);                  /* r: what is left, in 10 Hz */
    b[k++] = (char)('0' + udiv(mhz, 100, &mhz));
    b[k++] = (char)('0' + udiv(mhz, 10, &mhz));
    b[k++] = (char)('0' + mhz);
    b[k++] = '.';
    r = udiv(r, 10, &mhz);
    b[k++] = (char)('0' + udiv(r, 1000, &r));
    b[k++] = (char)('0' + udiv(r, 100, &r));
    b[k++] = (char)('0' + udiv(r, 10, &r));
    b[k++] = (char)('0' + r);
    b[k] = 0;
    text_c(&F_S8, 57, b, C_DIM, C_BG);
    lcd_rect(0, 76, WIDTH, 1, 0x2104u);
    text_c(&F_S8, 300, "OK:send #:del P1:clr P2:read", 0x7BEFu, C_BG);
}

static void nb_show(uint32_t slot)                 /* an iPhone-style banner on home for a new message */
{
    uint32_t n = tlog[slot].len, i;
    rcard(6, 4, 228, 64, 0x2945u);
    rbox(14, 12, 26, 26, C_PURP);
    draw_icon(13, 15, 13, C_TEXT, C_PURP);
    text(&F_S8, 48, 16, "MESSAGES", C_DIM, 0x2945u);
    text(&F_S8, 202, 16, "now", C_DIM, 0x2945u);
    ln_clear(26);
    for (i = 0; i < 24u && i < n; i++)
        ln[i] = tlog[slot].t[i];
    if (n > 24u)
        ln[21] = ln[22] = ln[23] = '.';
    ln[i] = 0;
    text(&F_S8, 14, 44, ln, C_TEXT, 0x2945u);
    nb_left = 3000;                                /* about six seconds */
}

static void t_draw_note(void)
{
    uint32_t n;
    if (in_menu != SCR_TEXT)                       /* listening in the background from home: no drawing */
        return;
    ln_clear(27);
    if (t_note)
        ln_str(0, t_note);
    else if (t_pending) {
        ln_str(0, "Sending, try");
        ln[13] = (char)('0' + t_tries);
        ln_str(15, "of 8");
    } else if (!t_can_tx)
        ln_str(0, "Receive only here");
    for (n = 27; n && (ln[n - 1u] == ' ' || !ln[n - 1u]); n--)
        ;
    ln[n] = 0;
    lcd_rect(0, 238, WIDTH, 17, C_BG);
    text_c(&F_S8, 238, ln, C_DIM, C_BG);
}

static void t_set_note(const char *s)
{
    t_note = s;
    t_note_left = 2500;
    t_draw_note();
}

/* 8.5: OK with nothing typed sends where this radio is, as "@+047.97890,-122.20150". The radio that gets it
   shows how far and which way that is from itself ("@ 1.2 mi NE"); one without a position shows it as sent. */
static uint32_t pos_num(const uint8_t *s)          /* "sddd.ddddd" to 1/10000 minute of arc: the digits as one number, times 6 */
{
    uint32_t v = 0;
    for (uint32_t i = 1; i < 10u; i++)
        if (i != 4u)
            v = v * 10u + (uint32_t)(s[i] - '0');
    v *= 6u;
    return s[0] == '-' ? 0u - v : v;
}
static uint32_t t_store(const uint8_t *s, uint32_t n, uint32_t st)
{
    uint32_t i;
    if (st == TS_GOT && n == 22u && s[0] == '@' && s[5] == '.' && s[11] == ',' && rp_pos()) {
        uint32_t b, r, d = geo(rp_lat, rp_lon, (int32_t)pos_num(s + 1), (int32_t)pos_num(s + 12), &b);
        if (d) {
            ln_clear(14);
            ln_num(2, udiv(d, 100, &r), 3, ' ');
            ln[5] = '.';
            ln[6] = (char)('0' + udiv(r, 10, &r));
            ln_str(8, "mi");
            ln_str(11, wind8[udiv(b * 2u + 45u, 90, &r) & 7u]);
            for (i = 0; ln[i + 2u] == ' '; i++)    /* "@ 1.2 mi NE": the @ goes right before the first digit */
                ;
            ln[i] = '@';
            s = (const uint8_t *)ln + i;
            for (n = 0; s[n + 1u] && !(s[n] == ' ' && s[n + 1u] == ' '); n++)
                ;
            if (s[n] != ' ')
                n++;
        }
    }
    for (i = 0; i < T_LOG && tlog[i].st; i++)
        ;
    if (i == T_LOG) {                              /* full: the oldest goes */
        for (i = 0; i + 1 < T_LOG; i++) {
            tlog[i].st = tlog[i + 1].st;
            tlog[i].len = tlog[i + 1].len;
            for (uint32_t j = 0; j < T_MAX; j++)
                tlog[i].t[j] = tlog[i + 1].t[j];
        }
        t_outslot = t_outslot ? t_outslot - 1u : 99u;
    }
    tlog[i].st = (uint8_t)st;
    tlog[i].len = (uint8_t)n;
    for (uint32_t j = 0; j < n; j++)
        tlog[i].t[j] = (char)s[j];
    t_draw_msgs();
    return i;
}

static void t_common(uint32_t size)
{
    rf_write(0x70, (1u << 7) | 96u);
    rf_write(0x72, 4646);
    rf_write(0x58, 0x0301);
    rf_write(0x5A, 0x3072);
    rf_write(0x5B, 0x576C);
    rf_write(0x5C, 0x5625);
    rf_write(0x5D, size << 8);
}

static void t_rx_restart(void)
{
    rf_write(0x59, 0xC008);
    rf_write(0x59, 0x0008);
    rf_write(0x02, 0);
    rf_write(0x59, 0x1008);
}

static void t_modem_rx(void)
{
    t_mdc = cid && in_menu != SCR_TEXT;
    if (t_mdc) {                                   /* MDC1200: 1200 bit/s, the 4 last sync bytes as they are on the air, 14 bytes */
        rf_write(0x70, 0x00E0);
        rf_write(0x72, 12389);
        rf_write(0x58, 0x3F03);
        rf_write(0x5A, 0x7240);
        rf_write(0x5B, 0x99A7);
        rf_write(0x5C, 0x5625);
        rf_write(0x5D, 13u << 8);
    } else
        t_common(34);
    rf_write(0x5E, (64u << 3) | 1u);
    rf_write(0x3F, 0x3802 | (tail_on ? 0x0400u : 0) | (vox_lv ? 0x0020u : 0));   /* 8.0: + tail found, + VOX */
    t_rxact = 0;
    t_rx_restart();
}

static void t_scramble(uint8_t *p)
{
    uint32_t l = 0xA5;
    for (uint32_t i = 0; i < 32; i++) {
        p[i] ^= (uint8_t)l;
        l = ((l << 1) ^ ((l & 0x80u) ? 0x1Du : 0u)) & 0xFFu;
    }
}

static uint32_t t_sum(const uint8_t *p)
{
    uint32_t a = 0x5A;
    for (uint32_t i = 0; i < 4u + T_CHARS; i++)
        a += p[i];
    return a & 0xFFu;
}

/* One whole transmission of `count` packets. 1 = sent, 0 = the chip never reported a packet finished. */
static uint32_t t_transmit(uint8_t (*pk)[32], uint32_t count)
{
    uint32_t dev, ok = 1;
    tx_plain = 1;
    t_self = 1;                                    /* our own packet: background listening stays as it is */
    tx_start();
    t_self = 0;
    tx_plain = 0;
    dev = rf_read(0x40);
    rf_write(0x40, (dev & 0xF000u) | 1300u);
    rf_write(0x2B, 5);
    t_common(32);
    for (uint32_t n = 0; ok && n < count; n++) {
        uint8_t *p = pk[n];
        uint32_t done = 0;
        p[0] = 0xB5;
        p[29] = (uint8_t)t_sum(p);
        p[30] = p[31] = 0x55;
        t_scramble(p);
        rf_write(0x59, 0xC0F8);
        rf_write(0x59, 0x00F8);
        rf_write(0x02, 0);
        rf_write(0x3F, 0x8000);
        delay_ms(n ? 20 : 30);
        for (uint32_t i = 0; i < 32; i += 2)
            rf_write(0x5F, ((uint32_t)p[i + 1] << 8) | p[i]);
        rf_write(0x59, 0x08F8);
        for (uint32_t i = 0; !done && i < 220u; i++) {
            delay_ms(5);
            t_now += 5;
            if (rf_read(0x0C) & 1u) {
                rf_write(0x02, 0);
                done = (rf_read(0x02) >> 15) & 1u;
            }
        }
        rf_write(0x59, 0x00F8);
        rf_write(0x02, 0);
        t_ntx++;
        t_ndone += done;
    }
    delay_ms(100);
    t_now += 150;
    rf_write(0x40, dev);
    tx_stop();
    rf_write(0x2B, t_saved[9]);
    t_modem_rx();
    t_lastbusy = t_now;                            /* our own carrier counts as the channel being busy */
    return ok;
}

static uint32_t t_send_out(void)
{
    uint8_t pk[2][32];
    uint32_t r, total = udiv(t_outlen + T_CHARS - 1u, T_CHARS, &r);
    if (!total)
        total = 1;
    for (uint32_t part = 0; part < total; part++) {
        for (uint32_t i = 0; i < 32; i++)
            pk[part][i] = 0;
        pk[part][1] = (uint8_t)t_me;
        pk[part][2] = (uint8_t)t_outid;
        pk[part][3] = (uint8_t)((part << 4) | total);
        for (uint32_t i = 0; i < T_CHARS && part * T_CHARS + i < t_outlen; i++)
            pk[part][4 + i] = t_out[part * T_CHARS + i];
    }
    return t_transmit(pk, total);
}

static void t_end_send(uint32_t st, const char *note)
{
    bt_line(st == TS_OK ? 'K' : 'X', "", 0);
    t_pending = 0;
    if (t_outslot < T_LOG && tlog[t_outslot].st == TS_SENDING)
        tlog[t_outslot].st = (uint8_t)st;
    t_draw_msgs();
    t_set_note(note);
}

static void t_start_send(const uint8_t *s, uint32_t n)
{
    if (!t_can_tx) {
        t_set_note("No transmit on this freq.");
        return;
    }
    if (t_pending) {
        t_set_note("Wait: still sending");
        return;
    }
    for (uint32_t i = 0; i < n; i++)
        t_out[i] = s[i];
    t_outlen = n;
    t_outid = t_nextid;
    t_nextid = (t_nextid + 1u) & 0xFFu;
    t_tries = 1;
    t_pending = 1;
    t_note = 0;
    t_outslot = t_store(s, n, TS_SENDING);
    t_draw_note();
    if (!t_send_out())
        t_end_send(TS_FAIL, "TX failed: no done flag");
    t_retry_at = t_now + 1700u + (t_now & 0x1FFu);
}

/* MDC1200 received: undo the send side (bit = previous ^ air bit ^ 1, the sync ends in a 1), de-interleave,
   check the CRC. Checked against the encoder in mdc/rx2.py. */
static uint32_t cid_last, dt_rn;
static char dt_rx[17];
static void mdc_take(void)
{
    uint8_t raw[14], d[14];
    uint32_t prev = 1, n, k;
    char m[12];
    for (n = 0; n < 14u; n++) {
        uint32_t a = t_rx[n] ^ (t_neg ? 0xFFu : 0), o = 0;
        for (k = 0; k < 8u; k++) {
            prev ^= ((a >> (7u - k)) & 1u) ^ 1u;
            o = (o << 1) | prev;
        }
        raw[n] = (uint8_t)o;
    }
    for (n = 0; n < 14u; n++)
        d[n] = 0;
    n = 0;
    for (uint32_t i = 0; i < 16u; i++)             /* bit n of the result came from air position m*16 + i */
        for (uint32_t m = 0, q = i; m < 7u; m++, n++, q += 16u)
            if ((raw[q >> 3] >> (7u - (q & 7u))) & 1u)
                d[n >> 3] |= (uint8_t)(1u << (n & 7u));
    k = 0;
    for (n = 0; n < 4u; n++) {
        k ^= d[n];
        for (uint32_t b = 0; b < 8u; b++)
            k = k & 1u ? (k >> 1) ^ 0x8408u : k >> 1;
    }
    if ((k ^ 0xFFFFu) != (uint32_t)(d[4] | d[5] << 8))
        return;
    cid_last = (uint32_t)d[2] << 8 | d[3];
    m[0] = 'M'; m[1] = 'D'; m[2] = 'C'; m[3] = ' ';
    for (n = 0; n < 4u; n++) {
        k = (cid_last >> (12u - 4u * n)) & 15u;
        m[4 + n] = (char)(k < 10u ? '0' + k : 'A' + k - 10u);
    }
    m[8] = 0;
    note(m);
    sq_note = 250;
}

/* DTMF heard: digits within three seconds of each other build one line, shown on home and in the DTMF app. */
static uint32_t dt_rat;
static void dtmf_got(uint32_t c)
{
    if (rxf() >= 10800000u && rxf() < 11800000u)  /* 8.1c: a VOR's 1020 Hz ident is not DTMF */
        return;
    if (up_s - dt_rat > 3u || dt_rn >= 16u)
        dt_rn = 0;
    dt_rat = up_s;
    dt_rx[dt_rn++] = "0123456789ABCD*#"[c];
    dt_rx[dt_rn] = 0;
    {
        char m[22];
        uint32_t n = 0;
        m[n++] = 'D'; m[n++] = 'T'; m[n++] = 'M'; m[n++] = 'F'; m[n++] = ' ';
        for (uint32_t i = 0; i < dt_rn && n < 21u; i++)
            m[n++] = dt_rx[i];
        m[n] = 0;
        note(m);
        sq_note = 200;
    }
}

static void t_take(void)
{
    uint8_t *p = t_rx;
    uint32_t total, part, from, id;
    t_scramble(p);
    if (p[0] != 0xB5 || p[29] != t_sum(p)) {
        t_nbad++;
        t_draw_note();
        return;
    }
    t_nok++;
    t_draw_note();
    if (p[3] == 0) {                               /* a reply: only one for our waiting message counts */
        if (t_pending && p[4] == t_me && p[5] == t_outid)
            t_end_send(TS_OK, "Delivered");
        return;
    }
    total = p[3] & 0x0Fu;
    part = p[3] >> 4;
    if (total > 2u || part >= total)
        return;
    from = p[1];
    id = p[2];
    if (t_has_last && t_last_from == from && t_last_id == id) {    /* a repeat: our reply was missed */
        if (part + 1u == total) {
            t_reply_due = 1; t_reply_to = from; t_reply_id = id; t_reply_at = t_now + 250u;
        }
        return;
    }
    if (!t_join_act || t_join_from != from || t_join_id != id) {
        t_join_act = 1;
        t_join_from = from;
        t_join_id = id;
        t_join_total = total;
        t_join_have = 0;
        for (uint32_t i = 0; i < T_MAX; i++)
            t_join[i] = 0;
    }
    t_join_at = t_now;
    for (uint32_t i = 0; i < T_CHARS; i++) {
        uint32_t c = p[4 + i];
        t_join[part * T_CHARS + i] = (uint8_t)(c == 0 || (c >= 0x20u && c < 0x7Fu) ? c : '?');
    }
    t_join_have |= 1u << part;
    if (t_join_have == (1u << t_join_total) - 1u) {
        uint32_t n = 0;
        while (n < T_MAX && t_join[n])
            n++;
        t_join_act = 0;
        t_has_last = 1;
        t_last_from = from;
        t_last_id = id;
        t_say_slot = t_store(t_join, n, TS_GOT);
        bt_line('R', (const char *)t_join, n);
        t_say_due = 1;                             /* chime, then read it out unless Speak is off */
        t_set_note("New message");
        bl_wake();
        t_reply_due = 1; t_reply_to = from; t_reply_id = id;
        t_reply_at = t_now + 250u + (total - 1u - part) * 1000u;
    }
}

static void t_word(void)
{
    uint32_t w = rf_read(0x5F);
    if (t_rxi < 32u) t_rx[t_rxi] = (uint8_t)w;
    if (t_rxi + 1u < 32u) t_rx[t_rxi + 1u] = (uint8_t)(w >> 8);
    t_rxi = t_rxi + 2u > 32u ? 32u : t_rxi + 2u;
}

/* From the sync word to the end of a packet (under a second) this stays with the chip. */
static void t_modem_poll(void)
{
    uint32_t wait = 0, flags;
    for (uint32_t n = 0; n < 1000u; n++) {
        if (!(rf_read(0x0C) & 1u)) {
            if (!t_rxact)
                return;
            if (!wait) {
                t_rxact = 0;
                t_rx_restart();
                return;
            }
            wait--;
            delay_ms(2);
            t_now += 2;
            continue;
        }
        rf_write(0x02, 0);
        flags = rf_read(0x02);
        if (flags & 2u) {
            if (in_menu != SCR_TEXT) {             /* on home: the warble is not for the ears */
                text_hush = 60;
                if (is_open)
                    squelch(0);
            }
            t_nsync++;
            t_neg = (rf_read(0x0B) >> 7) & 1u;
            t_rxact = 1;
            t_rxi = 0;
            wait = 350;
        }
        if ((flags & 0x1000u) && t_rxact) {
            t_word();
            wait = 350;
        }
        if ((flags & 0x0400u) && is_open && (rx_tone() || rx_dcs())) {   /* the other radio's tail tone: shut now */
            text_hush = 20;
            squelch(0);
        }
        if (flags & 0x0020u)                       /* VOX: a voice at the microphone */
            vox_hit = 1;
        if (flags & 0x0800u)                       /* a DTMF digit */
            dtmf_got((rf_read(0x0B) >> 8) & 15u);
        if ((flags & 0x2000u) && t_rxact)
            while (t_rxi < (t_mdc ? 14u : 32u))
                t_word();
        else if (flags & 0x2000u)
            t_rx_restart();
        if (t_rxact && t_rxi >= (t_mdc ? 14u : 32u)) {
            t_rxact = 0;
            R32(GPIOC + BSRR) = LAMP;
            if (t_mdc)
                mdc_take();
            else
                t_take();
            R32(GPIOC + BRR) = LAMP;
            t_rx_restart();
        }
    }
}

/* Called every 2 ms while the app is open. */
static void t_poll(void)
{
    uint32_t quiet;
    t_now += 2;
    if (t_tapleft && !--t_tapleft)
        t_tapkey = 99;
    if (t_note_left && !--t_note_left) {
        t_note = 0;
        t_draw_note();
    }
    if (t_join_act && t_now - t_join_at >= 40000u)
        t_join_act = 0;
    if ((rf_read(0x67) & 0x1FFu) >= sq_look(freq))
        t_lastbusy = t_now;
    t_modem_poll();
    quiet = t_now - t_lastbusy >= 150u;
    if (t_reply_due && (int32_t)(t_now - t_reply_at) >= 0) {
        if (quiet && t_can_tx) {
            uint8_t pk[1][32];
            for (uint32_t i = 0; i < 32; i++)
                pk[0][i] = 0;
            pk[0][1] = (uint8_t)t_me;
            pk[0][4] = (uint8_t)t_reply_to;
            pk[0][5] = (uint8_t)t_reply_id;
            t_reply_due = 0;
            t_transmit(pk, 1);
        } else if (!t_can_tx || t_now - t_reply_at >= 3000u)
            t_reply_due = 0;
    } else if (t_say_due && !t_reply_due) {       /* read the new message out, once it has been confirmed */
        t_say_due = 0;
        bl_wake();
        if (in_menu == SCR_HOME && t_say_slot < T_LOG)
            nb_show(t_say_slot);                   /* heard from home: an iPhone-style banner, OK opens it */
        msg_chime();
        if (!no_speak && t_say_slot < T_LOG && tlog[t_say_slot].st == TS_GOT) {
            speak(tlog[t_say_slot].t, tlog[t_say_slot].len);
            t_modem_rx();
            t_now += 3000u;
            t_lastbusy = t_now;
        }
    } else if (t_pending && (int32_t)(t_now - t_retry_at) >= 0 && (quiet || t_now - t_retry_at >= 5000u)) {
        if (t_tries >= 8u)
            t_end_send(TS_FAIL, "Not confirmed");
        else {
            t_tries++;
            t_draw_note();
            if (!t_send_out())
                t_end_send(TS_FAIL, "TX failed: no done flag");
            t_retry_at = t_now + 1700u + (t_now & 0x1FFu);
        }
    }
}

static void t_open(void)
{
    if (mode == M_FM)
        set_mode(before_fm);
    scanning = 0;
    if (is_open)
        squelch(0);
    in_menu = SCR_TEXT;
    t_can_tx = tx_ok() && tx_freq() == freq;       /* simplex only, and only where the radio may transmit */
    nb_left = 0;
    t_frame();
    if (!t_me) {
        t_me = ((tick_seed ^ (tick_seed >> 8) ^ batt) & 0xFFu) | 1u;
        t_nextid = (tick_seed >> 3) & 0xFFu;
    }
    t_tapkey = 99;
    t9_n = 0;
    t_pending = t_reply_due = t_join_act = 0;
    t_note = 0;
    t_lastbusy = t_now;
    for (uint32_t i = 0; i < 10; i++)
        t_saved[i] = (uint16_t)rf_read(t_regs[i]);
    t_armed = 1;
    t_modem_rx();
    t_draw_msgs();
    t_draw_comp();
    t_draw_note();
}

static void t_bg_stop(void)
{
    if (t_armed && in_menu != SCR_TEXT && !t_self)
        t_close();
}

static void t_bg_arm(void)
{
    if (!t_me) {
        t_me = ((tick_seed ^ (tick_seed >> 8) ^ batt) & 0xFFu) | 1u;
        t_nextid = (tick_seed >> 3) & 0xFFu;
    }
    t_can_tx = tx_ok() && tx_freq() == freq;
    t_pending = 0;                                 /* a reply or a message still to announce stays due */
    t_note = 0;
    t_lastbusy = t_now;
    for (uint32_t i = 0; i < 10; i++)
        t_saved[i] = (uint16_t)rf_read(t_regs[i]);
    t_armed = 1;
    t_modem_rx();
}

/* Bluetooth, continued: watch the connected pin, take whole lines from the phone, answer them. */
static void bt_dec(uint32_t v)
{
    char b[11];
    uint32_t n = 0, r;
    do {
        v = udiv(v, 10, &r);
        b[n++] = (char)('0' + r);
    } while (v);
    while (n)
        put((uint8_t)b[--n]);
}

static void bt_deg(int32_t v)                      /* 1/10000 minute of arc to 1/100000 degree */
{
    uint32_t m = v < 0 ? (uint32_t)-v : (uint32_t)v, r;
    if (v < 0)
        put('-');
    bt_dec(udiv(m, 6, &r));
}

static void bt_status(void)                        /* S;hz;name;S units;open;tx;battery %;lat,lon */
{
    uint32_t c, r, w = batt_bar();
    put('S');
    put(';');
    bt_dec(mode == M_FM ? fm * 100000u : freq * 10u);
    put(';');
    if (mode == M_FM)
        puts_("FM radio");
    else if (mode == M_CH)
        puts_(CH(ch).name);
    else if ((c = chan_at(freq)) != 0)
        puts_(CH(c - 1u).name);
    else
        puts_("VFO");
    put(';');
    bt_dec(mode == M_FM ? 0 : s_level());
    put(';');
    put(is_open ? '1' : '0');
    put(';');
    put(txing ? '1' : '0');
    put(';');
    bt_dec(batt ? udiv(w * 100u, 22, &r) : 0);
    put(';');
    if (g_fix) {
        bt_deg(g_lati);
        put(',');
        bt_deg(g_loni);
    }
    put(';');                                      /* 6.0: mode;channel+1;level;squelch;scan;dual;screen */
    put(mode == M_FM ? 'F' : mode == M_CH ? 'C' : 'V');
    put(';');
    bt_dec(mode == M_CH ? ch + 1u : mode == M_VFO ? chan_at(freq) : 0);
    put(';');
    bt_dec(mode == M_FM ? 0 : rssi);
    put(';');
    bt_dec(sql);
    put(';');
    put(scanning ? '1' : '0');
    put(';');
    put(dual ? '1' : '0');
    put(';');
    bt_dec(in_menu);
    eol();
}

/* ---- update over Bluetooth -----------------------------------------------------------------------
   The computer sends "U<length>,<crc32>"; the radio says OK, copies the routine below into RAM and runs
   it from there with interrupts off, because it rewrites the very flash the firmware runs from. It asks
   for page after page ("N" + 3 hex digits); the computer answers A5 5A, the page number (2 bytes), 1024
   bytes and their CRC32. The program's first page (its start address, which the loader checks) is erased
   first and written last: an update cut off half way leaves the loader waiting for the cable, never a
   half-program that starts. The loader (below 0x08001000) is never touched. Everything the routine uses
   lives inside it: no calls out, no tables, no division (the flash it would read may be blank). */
#define OTA_RAM 0x20002000u                        /* the routine runs here (4 KB) */
#define OTA_B0  0x20003000u                        /* the new first page, kept until the end */
#define OTA_BUF 0x20003400u                        /* the page coming in */
#define OTA_ATTR __attribute__((section(".ota"), always_inline)) static inline
OTA_ATTR void ota_tx(uint32_t c)
{
    while (!(R32(0x4001381Cu) & 0x80u))
        ;
    R32(0x40013828u) = c;
}
OTA_ATTR void ota_hex3(uint32_t v)
{
    for (int32_t sh = 8; sh >= 0; sh -= 4) {
        uint32_t d = (v >> sh) & 15u;
        ota_tx(d < 10u ? '0' + d : 'A' - 10u + d);
    }
}
OTA_ATTR int32_t ota_rx(uint32_t ms)                /* the next byte, or -1 after ms of silence */
{
    for (;;) {
        uint32_t st = R32(0x4001381Cu);
        if (st & 0x0Fu)
            R32(0x40013820u) = 0x0Fu;
        if (st & 0x20u)
            return (int32_t)(R32(0x40013824u) & 0xFFu);
        if (R32(0xE000E010u) & 0x10000u) {         /* a millisecond went by */
            if (!ms)
                return -1;
            ms--;
        }
    }
}
OTA_ATTR uint32_t ota_crc(uint32_t c, const volatile uint8_t *p, uint32_t n)
{
    while (n--) {
        c ^= *p++;
        for (uint32_t k = 0; k < 8u; k++)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c;
}
OTA_ATTR uint32_t ota_fwait(void)
{
    for (uint32_t i = 0; i < 0x400000u; i++) {
        uint32_t st = R32(0x4002200Cu);
        if (!(st & 1u))
            return (st & 0x14u) ? 0u : 1u;
    }
    return 0;
}
OTA_ATTR uint32_t ota_erase(uint32_t a)
{
    uint32_t ok;
    if (a < 0x08001000u || a >= 0x0801F000u)       /* never the loader, never the settings */
        return 0;
    R32(0x4002200Cu) = 0x35u;
    if (!ota_fwait())
        return 0;
    R32(0x40022010u) |= 2u;
    R32(0x40022014u) = a;
    R32(0x40022010u) |= 0x40u;
    ok = ota_fwait();
    R32(0x40022010u) &= ~2u;
    return ok;
}
OTA_ATTR uint32_t ota_prog(uint32_t a, const volatile uint8_t *p)   /* one erased page, then compared */
{
    volatile uint16_t *f = (volatile uint16_t *)a;
    uint32_t ok = a >= 0x08001000u && a < 0x0801F000u;
    R32(0x4002200Cu) = 0x35u;
    for (uint32_t i = 0; ok && i < 512u; i++) {
        uint32_t v = p[2u * i] | ((uint32_t)p[2u * i + 1u] << 8);
        if (v == 0xFFFFu)
            continue;
        ok = ota_fwait();
        if (!ok)
            break;
        R32(0x40022010u) |= 1u;
        f[i] = (uint16_t)v;
        ok = ota_fwait();
        R32(0x40022010u) &= ~1u;
    }
    for (uint32_t i = 0; ok && i < 512u; i++)
        ok = f[i] == (uint16_t)(p[2u * i] | ((uint32_t)p[2u * i + 1u] << 8));
    return ok;
}
OTA_ATTR void ota_lcd(uint32_t b, uint32_t dc)       /* one byte to the screen: command (dc 0) or data */
{
    R32(GPIOC + BRR) = LCD_CS;
    R32(GPIOC + (dc ? BSRR : BRR)) = LCD_DC;
    R32(GPIOC + BRR) = LCD_WR;
    R16(GPIOB + ODR) = (uint16_t)((R16(GPIOB + ODR) & 0x00FFu) | (b << 8));
    __asm__ volatile("nop");
    R32(GPIOC + BSRR) = LCD_WR;
    R32(GPIOC + BSRR) = LCD_CS;
}
OTA_ATTR void ota_bar(uint32_t w, uint32_t color)   /* the progress bar, 20..220 x 200..213 */
{
    if (!w)
        return;
    ota_lcd(0x2A, 0); ota_lcd(0, 1); ota_lcd(20, 1); ota_lcd(0, 1); ota_lcd(19u + w, 1);
    ota_lcd(0x2B, 0); ota_lcd(0, 1); ota_lcd(200, 1); ota_lcd(0, 1); ota_lcd(213, 1);
    ota_lcd(0x2C, 0);
    for (uint32_t n = w * 14u; n; n--) {
        ota_lcd(color >> 8, 1);
        ota_lcd(color & 0xFFu, 1);
    }
}
__attribute__((section(".ota"), noinline, used)) void ota_run(uint32_t len, uint32_t crc, uint32_t np, uint32_t step)
{
    volatile uint8_t *b0 = (volatile uint8_t *)OTA_B0, *buf = (volatile uint8_t *)OTA_BUF;
    uint32_t page = 0;
    R32(0x40022000u) &= ~0x10u;                    /* as the loader does: no prefetch while flash is written */
    if (R32(0x40022010u) & 0x80u) {
        R32(0x40022004u) = 0x45670123u;
        R32(0x40022004u) = 0xCDEF89ABu;
    }
    for (;;) {
        volatile uint8_t *dst = page ? buf : b0;
        uint32_t n, want = 0, got;
        int32_t c = -1, prev = -1, lo, hi;
        ota_tx('N');
        ota_hex3(page);
        ota_tx('\n');
        for (;;) {                                 /* A5 5A starts a page */
            c = ota_rx(1500);
            if (c < 0 || (prev == 0xA5 && c == 0x5A))
                break;
            prev = c;
        }
        if (c < 0)
            continue;                              /* silence: ask again */
        lo = ota_rx(400);
        hi = ota_rx(400);
        if (lo < 0 || hi < 0 || (uint32_t)(lo | (hi << 8)) != page)
            continue;
        for (n = 0; n < 1028u; n++) {
            c = ota_rx(400);
            if (c < 0)
                break;
            if (n < 1024u)
                dst[n] = (uint8_t)c;
            else
                want |= (uint32_t)c << (8u * (n - 1024u));
        }
        if (n < 1028u)
            continue;
        got = ~ota_crc(0xFFFFFFFFu, dst, 1024u);
        if (got != want)
            continue;                              /* spoiled on the way: ask again */
        if (!ota_erase(0x08001000u + (page << 10)))    /* page 0 too: from now on the loader waits for the cable */
            continue;
        if (page && !ota_prog(0x08001000u + (page << 10), dst)) {
            ota_erase(0x08001000u + (page << 10));
            continue;
        }
        ota_bar(((page + 1u) * step) >> 16, 0x368Bu);
        if (++page < np)
            continue;
        if (ota_prog(0x08001000u, b0)                /* last: the start address */
            && ~ota_crc(0xFFFFFFFFu, (const volatile uint8_t *)0x08001000u, len) == crc) {
            ota_tx('D');
            ota_tx('\n');
            while (!(R32(0x4001381Cu) & 0x40u))
                ;
            for (uint32_t ms = 300; ms; )           /* time for the Bluetooth chip to pass it on */
                if (R32(0xE000E010u) & 0x10000u)
                    ms--;
            R32(0xE000ED0Cu) = 0x05FA0004u;          /* restart: the loader starts the new program */
            for (;;)
                ;
        }
        ota_tx('E');                               /* did not check out: all over again */
        ota_tx('\n');
        ota_bar(200, 0x18E3u);
        page = 0;
    }
}
extern const uint32_t __ota_start[], __ota_end[];
static void ota_start(uint32_t len, uint32_t crc)
{
    uint32_t np = (len + 1023u) >> 10, r, step = udiv(200u << 16, np, &r);
    uint32_t *d = (uint32_t *)OTA_RAM;
    lcd_clear();
    text_c(&F_MED, 120, "Updating", C_TEXT, C_BG);
    text_c(&F_S8, 150, "over Bluetooth", C_DIM, C_BG);
    lcd_rect(18, 198, 204, 18, C_TILE);
    lcd_rect(20, 200, 200, 14, C_BG);
    text_c(&F_S8, 236, "Don't turn the radio off", C_ORNG, C_BG);
    text_c(&F_S8, 256, "It restarts by itself", C_DIM, C_BG);
    for (uint32_t i = 0; i < 200000u && u1q_r != u1q_w; i++)   /* let the OK go out */
        ;
    for (uint32_t i = 0; i < 200000u && !(U_ISR & 0x40u); i++)
        ;
    __asm__ volatile("cpsid i");
    R32(0x40013800u) &= ~0xA0u;                    /* the routine listens and talks without interrupts */
    u1q_on = 0;
    NVIC_ICER = 0xFFFFFFFFu;
    for (const uint32_t *p = __ota_start; p < __ota_end; p++)
        *d++ = *p;
    __asm__ volatile("dsb\n isb");
    ((void (*)(uint32_t, uint32_t, uint32_t, uint32_t))(OTA_RAM + (((uint32_t)ota_run & ~1u) - (uint32_t)__ota_start) + 1u))(len, crc, np, step);
}

static uint32_t bt_num(uint32_t i)                 /* the decimal number in the command from place i */
{
    uint32_t n = 0;
    for (; i < 12u && btl[i] >= '0' && btl[i] <= '9'; i++)
        n = n * 10u + (uint32_t)(btl[i] - '0');
    return n;
}

static void bt_go_home(void)                       /* the computer needs the home screen: back, as a person would */
{
    for (uint32_t i = 0; i < 4u && in_menu != SCR_HOME; i++)
        on_key(K_BACK);
}

static void bt_cmd(void)
{
    ps_kick();
    char c = btl[0];
    uint32_t sane = c == '?' || c == 'S' || c == 'N' || c == 'F' || c == 'T' || c == 'K' || c == 'G' || c == 'C' || c == 'U' || c == 'L';
    for (uint32_t i = 1; i < btl_n && sane; i++)
        sane = btl[i] >= 0x20 && btl[i] < 0x7F;
    if (!sane) {                                   /* junk: the speed may be wrong */
        bt_bad++;
        return;
    }
    bt_good++;
    if (bt_ok < 2u) {                              /* two sensible lines at one speed settle it */
        bt_wait = 0;
        if (++bt_ok == 2u && in_menu == SCR_MENU && bt_sub == 1u)
            bt_page_draw();
    }
    if (c == 'L' && in_menu == SCR_HOME && !txing) {   /* 8.5: the link, over Bluetooth */
        bt_line('O', "K", 1);
        lk_run(1);
        home_draw();
    } else if (c == '?')
        bt_line('#', "UV32 fw " FW_VER, 99);
    else if (c == 'S')
        bt_status();
    else if (c == 'N') {                           /* N<name>: what the computer sees this module called */
        uint32_t i = 0;
        for (; i < 15u && btl[i + 1u]; i++)
            bt_name[i] = btl[i + 1u];
        bt_name[i] = 0;
        bt_line('O', "K", 1);
        if (in_menu == SCR_MENU)
            menu_draw();
    }
    else if (c == 'F') {                           /* F462562500: go there (VFO) */
        uint32_t hz = 0, r;
        for (uint32_t i = 1; i < 11u && btl[i] >= '0' && btl[i] <= '9'; i++)
            hz = hz * 10u + (uint32_t)(btl[i] - '0');
        if (hz >= 18000000u && hz <= 999000000u)
            bt_go_home();
        if (in_menu == SCR_HOME && hz >= 18000000u && hz <= 999000000u) {
            if (t_armed)
                t_close();
            freq = udiv(hz + 5u, 10, &r);
            set_mode(M_VFO);
            bt_line('O', "K", 1);
            bt_status();
        } else
            bt_line('E', "RR", 2);
    } else if (c == 'T' && btl_n > 1u) {           /* T<message>: send it as a radio text */
        if (in_menu != SCR_TEXT)
            bt_go_home();
        if (in_menu == SCR_HOME) {
            if (t_armed)
                t_close();
            t_open();
        }
        if (in_menu == SCR_TEXT && t_can_tx && !t_pending) {
            t_start_send((const uint8_t *)btl + 1, btl_n - 1u > T_MAX ? T_MAX : btl_n - 1u);
            bt_line('O', "K", 1);
        } else
            bt_line('E', "RR", 2);
    } else if (c == 'K' && btl[1] >= '0' && btl[1] <= '9') {   /* K<n>: key n pressed, as if on the radio */
        uint32_t n = bt_num(1);
        if (n < 20u) {
            bl_wake();
            on_key(n);
            bt_status();
        } else
            bt_line('E', "RR", 2);
    } else if (c == 'G' && btl[1] >= '0' && btl[1] <= '9') {   /* G<n>: channel n of the list (from 0) */
        uint32_t n = bt_num(1);
        if (n < NCHAN && CH(n).f)
            bt_go_home();
        if (in_menu == SCR_HOME && n < NCHAN && CH(n).f) {
            if (t_armed)
                t_close();
            ch = n;
            set_mode(M_CH);
            bt_line('O', "K", 1);
            bt_status();
        } else
            bt_line('E', "RR", 2);
    } else if (c == 'U' && btl[1] >= '0' && btl[1] <= '9') {   /* U<length>,<crc32 hex>: a new program comes next */
        uint32_t len = bt_num(1), crc = 0, i = 1;
        while (i < btl_n && btl[i] != ',')
            i++;
        for (i++; i < btl_n; i++) {
            char h = btl[i];
            crc = (crc << 4) | (uint32_t)(h >= 'a' ? h - 'a' + 10 : h >= 'A' ? h - 'A' + 10 : h - '0');
        }
        if (bt_ok == 2u && len >= 4096u && len <= 0x1E000u && (!batt || batt_bar() >= 6u)) {
            bt_line('O', "K", 1);
            ota_start(len, crc);                   /* does not come back */
        } else
            bt_line('E', "RR", 2);
    } else if (c == 'C') {                         /* C<n>: the channel list, 5 at a time from n */
        uint32_t n = bt_num(1), sent = 0;
        for (; n < NCHAN && sent < 5u; n++) {
            if (!CH(n).f)
                continue;
            puts_("c;");                           /* c;index;number;hz;name;flags */
            bt_dec(n);
            put(';');
            bt_dec(CH(n).num);
            put(';');
            bt_dec(CH(n).f * 10u);
            put(';');
            for (uint32_t j = 0; j < sizeof CH(n).name && CH(n).name[j]; j++)
                put((uint8_t)CH(n).name[j]);
            put(';');
            bt_dec(CH(n).flags);
            eol();
            sent++;
        }
        if (n < NCHAN) {
            puts_("c;more;");
            bt_dec(n);
        } else
            puts_("c;end");
        eol();
    }
}

static void bt_tick(void)
{
    static uint32_t deb;
    uint32_t c = bt_on && ((R16(GPIOA + IDR) >> 14) & 1u);
    if (c != bt_link) {
        if (++deb >= (c ? 25u : 250u)) {           /* on: steady 50 ms; off: half a second (the pin blips) */
            deb = 0;
            bt_route(c);
            if (in_menu == SCR_HOME && !nb_left)
                status_top(mode == M_FM ? 0 : s_level());
            else if (in_menu == SCR_MENU)
                menu_draw();
            bt_line('#', "UV32 fw " FW_VER " Bluetooth", 99);
        }
    } else
        deb = 0;
    if (bt_link && ++bt_wait >= 450u) {            /* about every 1.2 s */
        bt_wait = 0;
        if (bt_ok < 2u) {                          /* no speed yet: the next one */
            bt_ok = 0;
            bt_bi = bt_bi + 1u < sizeof bt_baud / sizeof bt_baud[0] ? bt_bi + 1u : 0;
            u1_speed(bt_brr());
            btl_n = 0;
            if (in_menu == SCR_MENU && bt_sub == 1u)
                bt_page_draw();
        } else if (bt_bad >= 6u && !bt_good) {     /* settled, yet only junk comes in: look again */
            bt_ok = 0;
            if (in_menu == SCR_MENU && bt_sub == 1u)
                bt_page_draw();
        }
        bt_bad = bt_good = 0;
    }
    while (bq_r != bq_w) {
        char ch_ = (char)bq[bq_r & 255u];
        bq_r++;
        if (ch_ == '\n' || ch_ == '\r') {
            if (btl_n) {
                btl[btl_n] = 0;
                bt_cmd();
            }
            btl_n = 0;
        } else if (btl_n < sizeof btl - 1u)
            btl[btl_n++] = ch_;
    }
}

static void t_close(void)
{
    if (!t_armed)
        return;
    t_armed = 0;
    for (uint32_t i = 0; i < T_LOG; i++)
        if (tlog[i].st == TS_SENDING)
            tlog[i].st = TS_FAIL;
    rf_write(0x3F, 0);
    rf_write(0x59, 0xC000);
    for (uint32_t i = 0; i < 10; i++)
        rf_write(t_regs[i], t_regs[i] == 0x59 ? t_saved[i] & 0x07FFu : t_saved[i]);
    rf_write(0x02, 0);
    rf_tune();
}


/* ---- word prediction for TEXT (like T9 on old phones) ------------------------------------------------
   One key press per letter; the word list (most common first) gives the word. 1 = next word, 0 = space. */
#include "t9dict.h"
static const uint8_t t9_key[26] = { 2,2,2,3,3,3,4,4,4,5,5,5,6,6,6,7,7,7,7,8,8,8,9,9,9,9 };
static uint8_t t9_seq[T_MAX];

/* Fill the word being typed into the composer: the pick-th whole-word match, else the start of a longer
   word, else the first letter of each key. */
static void t9_fill(void)
{
    const char *w = t9_words, *best = 0, *pre = 0;
    uint32_t seen = 0, total = 0;
    while (*w) {
        uint32_t len = 0, ok = 1;
        while (w[len]) len++;
        for (uint32_t i = 0; i < t9_n && ok; i++)
            ok = i < len && t9_key[w[i] - 'A'] == t9_seq[i];
        if (ok && len == t9_n) {
            if (seen == t9_pick) best = w;
            seen++;
            total++;
        } else if (ok && !pre)
            pre = w;
        w += len + 1u;
    }
    if (!best && total) {                          /* went past the last match: back to the first */
        t9_pick = 0;
        t9_fill();
        return;
    }
    for (uint32_t i = 0; i < t9_n; i++)
        t_comp[t9_start + i] = (uint8_t)(best ? best[i] : pre ? pre[i] : t_taps[t9_seq[i]][0]);
    t_clen = t9_start + t9_n;
}

static void t9_key_in(uint32_t d)
{
    if (d >= 2u && d <= 9u) {
        if (!t9_n)
            t9_start = t_clen;
        if (t9_start + t9_n < T_MAX) {
            t9_seq[t9_n++] = (uint8_t)d;
            t9_pick = 0;
            t9_fill();
        } else
            t_set_note("Message full");
    } else if (d == 1u) {                          /* next word that fits; or a full stop when none is typed */
        if (t9_n) {
            t9_pick++;
            t9_fill();
        } else if (t_clen < T_MAX)
            t_comp[t_clen++] = '.';
    } else if (d == 0u) {
        t9_n = 0;
        if (t_clen < T_MAX)
            t_comp[t_clen++] = ' ';
    }
    t_draw_comp();
}

static void t_key(uint32_t k)
{
    uint32_t d = k < 20u ? digit_of[k] : 0xFFu;
    if (k == K_BACK)
        tool_close();
    else if (d <= 9u && t9_on)
        t9_key_in(d);
    else if (d <= 9u) {
        if (t_tapkey == d && t_clen) {
            t_tapi = t_taps[d][t_tapi + 1u] ? t_tapi + 1u : 0;
            t_comp[t_clen - 1u] = (uint8_t)t_taps[d][t_tapi];
        } else if (t_clen < T_MAX) {
            t_tapi = 0;
            t_comp[t_clen++] = (uint8_t)t_taps[d][0];
        } else
            t_set_note("Message full");
        t_tapkey = d;
        t_tapleft = 500;
        t_draw_comp();
    } else if (k == K_HASH) {
        if (t9_on && t9_n) {                       /* take back the last key of the word */
            t9_n--;
            t9_pick = 0;
            if (t9_n)
                t9_fill();
            else
                t_clen = t9_start;
        } else if (t_clen)
            t_clen--;
        t_tapkey = 99;
        t_draw_comp();
    } else if (k == K_P2 && !t_pending) {         /* speak: what is typed, else the newest message received */
        uint32_t i = T_LOG;
        while (i && tlog[i - 1u].st != TS_GOT)
            i--;
        if (t_clen)
            speak((const char *)t_comp, t_clen);
        else if (i)
            speak(tlog[i - 1u].t, tlog[i - 1u].len);
        else
            speak("NO MESSAGES", 11);
        t_modem_rx();
        t_lastbusy = t_now;
    } else if (k == K_P1) {
        t_clen = 0;
        t_tapkey = 99;
        t_draw_comp();
    } else if (k == K_OK && !t_clen) {            /* 8.5: nothing typed: where I am */
        if (rp_pos() && !t_pending) {
            uint8_t m[24];
            uint32_t r;
            for (uint32_t i = 0; i < 2u; i++) {
                int32_t v = i ? rp_lon : rp_lat;
                uint32_t u = udiv((uint32_t)(v < 0 ? -v : v), 6, &r);
                ln_num(0, udiv(u, 100000, &u), 3, '0');
                ln_num(4, u, 5, '0');
                m[1u + i * 11u] = v < 0 ? '-' : '+';
                for (r = 0; r < 9u; r++)
                    m[2u + i * 11u + r] = (uint8_t)ln[r];
                m[5u + i * 11u] = '.';
            }
            m[0] = '@';
            m[11] = ',';
            t_start_send(m, 22);
        } else {
            if (!gps_on)                           /* the GPS comes on for it; it goes off again with the app */
                gps_start();
            t_set_note("Getting GPS position");
        }
    } else if (k == K_OK && t_clen) {
        uint32_t was = t_pending;
        t9_n = 0;
        t_start_send(t_comp, t_clen);
        if (!was && t_can_tx) {
            t_clen = 0;
            t_tapkey = 99;
            t_draw_comp();
        }
    } else if (k == K_STAR) {
        uint8_t m[8];
        uint32_t r, v = ++t_pings;
        m[0] = 'P'; m[1] = 'I'; m[2] = 'N'; m[3] = 'G'; m[4] = ' ';
        v = udiv(v, 10, &r); m[7] = (uint8_t)('0' + r);
        v = udiv(v, 10, &r); m[6] = (uint8_t)('0' + r);
        udiv(v, 10, &r); m[5] = (uint8_t)('0' + r);
        t_start_send(m, 8);
    }
}

/* ---- DTMF keypad: each key sends its two tones for a fifth of a second -----------------------------
   Experimental: the two tone generators (registers 0x70 to 0x72) as in the BK4819 family. */
static char dt_sent[20];
static uint32_t dt_n;

static void dt_draw(void)
{
    ln_clear(19);
    for (uint32_t i = 0; i < dt_n; i++)
        ln[i] = dt_sent[i];
    text(&F_MED, 10, 110, ln, C_ACCENT, C_BG);
    ln_clear(19);
    ln_str(0, "Heard ");
    for (uint32_t i = 0; i < dt_rn && i < 13u; i++)
        ln[6 + i] = dt_rx[i];
    text(&F_MED, 10, 140, ln, C_GREEN, C_BG);
}

static void dt_open(void)
{
    if (mode == M_FM)
        set_mode(before_fm);
    in_menu = SCR_DTMF;
    tool_bar("DTMF");
    freq_line(tx_freq(), 40, C_CYAN);
    ln_clear(21);
    ln_str(0, tx_ok() ? "Keys send tones" : "No transmit here");
    text(&F_MED, 6, 70, ln, tx_ok() ? C_TEXT : C_RED, C_BG);
    hint(6, 284, "0-9 * #: send that tone");
    hint(6, 301, "back: exit");
    dt_n = 0;
    dt_draw();
}

static void dt_key(uint32_t k)
{
    static const uint16_t rowf[4] = { 7196, 7950, 8796, 9715 }, colf[3] = { 12482, 13793, 15249 };
    uint32_t d = k < 20u ? digit_of[k] : 0xFFu, pos;
    if (k == K_BACK) {
        tool_close();
        return;
    }
    if (k == K_STAR) pos = 9;
    else if (k == K_HASH) pos = 11;
    else if (d == 0u) pos = 10;
    else if (d <= 9u) pos = d - 1u;
    else return;
    if (!tx_ok())
        return;
    if (dt_n == 19u)
        dt_n = 0;
    dt_sent[dt_n++] = k == K_STAR ? '*' : k == K_HASH ? '#' : (char)('0' + d);
    dt_draw();
    tx_start();
    {
        uint32_t c, rw = udiv(pos, 3, &c);
        rf_write(0x71, rowf[rw]);
        rf_write(0x72, colf[c]);
    }
    rf_write(0x70, 0xD3D3);
    delay_ms(200);
    rf_write(0x70, 0x0000);
    delay_ms(40);
    tx_stop();
}

/* ---- satellites: passes worked out by the loader page, shown and followed here ---------------------
   The page puts a table of coming passes into the image before loading (it finds it by "SATP").
   Each pass has nine samples from rise to set: direction, height above the horizon, and how fast the
   distance is changing (for the Doppler shift). The clock is the GPS's. Listen only. */
typedef struct { uint32_t t; uint16_t dur; uint8_t sat, maxel; uint8_t az[9], el[9]; int8_t rr[9]; uint8_t pad; } Pass;
/* 8.5: in the memory chip at SAX_BASE: "SAXB", when made, passes (16 bits), satellites (16 bits), 4 spare;
   then 16 satellites of 24 bytes (name, downlink, uplink, uplink tone number), then the passes. */
#define SAT_PASSES 890u
typedef struct { char name[8]; uint32_t down, up; uint8_t tone, pad[7]; } Sat;
#define ST_S(i) ((const Sat *)xr(SAX_BASE + 16u + (i) * 24u, 24, 2))
#define ST_P(i) ((const Pass *)xr(SAX_BASE + 400u + (i) * 36u, 36, 1))
static uint32_t st_first, st_sel, st_track, st_pass, st_last, st_seen;

/* Seconds since 1970 from the GPS's date and time; 0 if it has not given both yet. */
static uint32_t utc_now(void)
{
    static const uint16_t before[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    uint32_t y, m, d, days;
    if (!g_time[0] || !g_date[0])
        return 0;
    d = (uint32_t)(g_date[0] - '0') * 10u + (uint32_t)(g_date[1] - '0');
    m = (uint32_t)(g_date[3] - '0') * 10u + (uint32_t)(g_date[4] - '0');
    y = (uint32_t)(g_date[6] - '0') * 10u + (uint32_t)(g_date[7] - '0');
    if (m < 1u || m > 12u || y < 24u)
        return 0;
    days = 10957u + y * 365u + ((y + 3u) >> 2) + before[m - 1u] + (d - 1u) + ((y & 3u) == 0 && m > 2u ? 1u : 0u);
    return days * 86400u + ((uint32_t)(g_time[0] - '0') * 10u + (uint32_t)(g_time[1] - '0')) * 3600u
        + ((uint32_t)(g_time[3] - '0') * 10u + (uint32_t)(g_time[4] - '0')) * 60u
        + (uint32_t)(g_time[6] - '0') * 10u + (uint32_t)(g_time[7] - '0');
}

/* "1h23m" or "12m34s" into ln at `at` */
static void st_span(uint32_t at, uint32_t s)
{
    uint32_t r, a = udiv(s, 3600, &r), b;
    if (a) {
        ln_num(at, a > 99u ? 99u : a, 2, ' ');
        ln[at + 2] = 'h';
        ln_num(at + 3, udiv(r, 60, &b), 2, '0');
        ln[at + 5] = 'm';
    } else {
        ln_num(at, udiv(r, 60, &b), 2, ' ');
        ln[at + 2] = 'm';
        ln_num(at + 3, b, 2, '0');
        ln[at + 5] = 's';
    }
}

static void st_list(void)
{
    uint32_t now = utc_now(), row = 0, n = st_np, woke = xf_wake();
    gps_new = 0;
    ln_clear(21);
    if (!n)
        ln_str(0, "No passes loaded");
    else if (!now)
        ln_str(0, "Waiting for GPS time");
    else
        ln_str(0, "Next passes");
    text(&F_MED, 6, 34, ln, now && n ? C_GREEN : C_FREQ, C_BG);
    for (; now && st_first < n; st_first++) {      /* onwards from last time: the passes are in time order */
        const Pass *p = ST_P(st_first);
        if (p->t + p->dur >= now)
            break;
    }
    for (uint32_t i = st_first; row < 7u; i++, row++) {
        uint32_t sel = row == st_sel, bg = sel ? C_ACCENT : C_BG, fg = sel ? 0x0000u : C_TEXT;
        ln_clear(21);
        const Pass *p = ST_P(i);
        if (now && i < n && p->sat < st_ns) {
            ln_str(0, ST_S(p->sat)->name);
            ln[8] = ' ';
            if (p->t <= now)
                ln_str(9, "NOW");
            else
                st_span(9, p->t - now);
            ln_num(17, p->maxel, 2, ' ');
            ln[19] = 'o';
        } else {
            bg = C_BG;
        }
        text(&F_MED, 6, 62u + row * 26u, ln, fg, bg);
    }
    if (now && n && st_first >= n) {
        ln_clear(21);
        ln_str(0, "All past: get new ones");
        text(&F_MED, 6, 62, ln, C_RED, C_BG);
    }
    if (woke)
        hw_release();
}

static int32_t st_lerp(int32_t a, int32_t b, uint32_t fr)
{
    return a + (((b - a) * (int32_t)fr) >> 8);
}

/* The chosen pass: where to point, how long, and the receive frequency with its Doppler shift. */
static void st_follow(void)
{
    uint32_t woke = xf_wake();
    const Pass *p = ST_P(st_pass);
    const Sat *sa = ST_S(p->sat);
    uint32_t now = utc_now(), x = 0, seg, fr, r, k, f, az, el, down = sa->down;
    if (woke)
        hw_release();
    int32_t rr, a0, a1;
    gps_new = 0;
    if (!now)
        return;
    if (now > p->t)
        x = now - p->t >= p->dur ? 2047u : udiv((now - p->t) * 2048u, p->dur ? p->dur : 1u, &r);
    seg = x >> 8;
    fr = x & 255u;
    rr = st_lerp(p->rr[seg] * 100, p->rr[seg + 1] * 100, fr);
    a0 = p->az[seg];
    a1 = p->az[seg + 1];
    if (a1 - a0 > 90) a0 += 180;                   /* directions are stored halved: 180 is a full turn */
    else if (a0 - a1 > 90) a1 += 180;
    az = (uint32_t)st_lerp(a0 * 2, a1 * 2, fr);
    if (az >= 360u) az -= 360u;
    el = (uint32_t)st_lerp(p->el[seg], p->el[seg + 1], fr);
    if (txing)                                     /* talking on the uplink: the receiver is left alone */
        return;
    if (st_up) {                                   /* 8.5: the uplink is shifted the other way */
        k = udiv(st_up, 49965, &r);
        st_txf = rr >= 0 ? st_up + udiv((uint32_t)rr * k, 10000, &r) : st_up - udiv((uint32_t)(-rr) * k, 10000, &r);
        ln_clear(21);
        ln_str(0, "Uplink");
        ln_num(7, udiv(st_txf, 100000, &r), 3, ' ');
        ln[10] = '.';
        ln_num(11, udiv(r, 10, &r), 4, '0');
        text(&F_MED, 6, 208, ln, C_ORNG, C_BG);
    }
    k = udiv(down, 49965, &r);
    f = rr >= 0 ? down - udiv((uint32_t)rr * k, 10000, &r) : down + udiv((uint32_t)(-rr) * k, 10000, &r);
    if (f > freq + 30u || freq > f + 30u || st_last == 0) {        /* retune in steps of 300 Hz or more */
        freq = f;
        rf_tune();
        st_last = 1;
    }
    freq_line(freq, 62, C_CYAN);
    ln_clear(21);
    if (now < p->t) {
        ln_str(0, "Rises in");
        st_span(9, p->t - now);
    } else if (now < p->t + p->dur) {
        ln_str(0, "Up now,");
        st_span(8, p->t + p->dur - now);
        ln_str(15, "left");
    } else
        ln_str(0, "Pass is over");
    text(&F_MED, 6, 96, ln, now >= p->t && now < p->t + p->dur ? C_GREEN : C_FREQ, C_BG);
    ln_clear(21);
    ln_str(0, "Point");
    ln_num(6, az, 3, '0');
    ln_str(10, wind8[udiv(az * 2u + 45u, 90, &r) & 7u]);
    text(&F_MED, 6, 130, ln, C_TEXT, C_BG);
    ln_clear(21);
    ln_str(0, "Height");
    ln_num(7, el, 2, ' ');
    ln_str(10, "deg   max");
    ln_num(19, p->maxel, 2, ' ');
    text(&F_MED, 6, 156, ln, C_TEXT, C_BG);
    ln_clear(21);
    ln_str(0, "Shift");
    ln[6] = rr > 0 ? '-' : '+';
    k = freq > down ? freq - down : down - freq;
    ln_num(7, udiv(k, 100, &r), 2, ' ');
    ln[9] = '.';
    ln[10] = (char)('0' + udiv(r, 10, &r));
    ln_str(12, "kHz");
    text(&F_MED, 6, 182, ln, C_DIM, C_BG);
}

static void st_open(void)
{
    if (mode == M_FM)
        set_mode(before_fm);
    in_menu = SCR_SAT;
    st_track = st_sel = st_txf = 0;
    if (!gps_on)
        gps_start();
    tool_bar("SATELLITES");
    hint(6, 267, "up/down: choose");
    hint(6, 284, "OK: follow that pass");
    hint(6, 301, "back: exit");
    st_list();
}

static void st_key(uint32_t k)
{
    if (st_track) {
        if (k == K_BACK) {
            st_open();
        }
        return;
    }
    if (k == K_BACK)
        tool_close();
    else if (k == K_UP || k == K_DOWN) {
        st_sel = k == K_DOWN ? (st_sel < 6u ? st_sel + 1u : 0) : (st_sel ? st_sel - 1u : 6u);
        st_list();
    } else if (k == K_OK && utc_now() && st_first + st_sel < st_np) {
        st_pass = st_first + st_sel;
        st_track = 1;
        st_last = 0;
        scanning = 0;
        set_mode(M_VFO);
        in_menu = SCR_SAT;
        tool_bar("SATELLITES");
        ln_clear(21);
        {
            const Sat *sa = ST_S(ST_P(st_pass)->sat);
            ln_str(0, sa->name);
            st_up = sa->up;
            st_tn = sa->tone;
        }
        text(&F_MED, 6, 34, ln, C_ACCENT, C_BG);
        hint(6, 284, st_up ? "Talk button: the uplink." : "Listen only. Tunes itself.");
        hint(6, 301, "back: pass list");
        st_follow();
    }
}


/* ---- APRS: send your GPS position on 144.390 MHz -----------------------------------------------------
   Transmit only (the radio's received audio does not reach the processor, so it cannot decode).
   Bell 202 tones (1200 / 2200 Hz) from the radio chip's tone generator, register 0x71 = Hz x 10.3245,
   switched every 1/1200 s; AX.25 UI frame with HDLC flags, bit stuffing, NRZI and the X.25 check.
   Destination APZUV3, path WIDE1-1,WIDE2-1, symbol "/[" (person). Tone set-up as the UV-K5 family does it. */
static uint32_t ap_last, ap_sent, ap_edit;
static char ap_buf[7];
static const uint8_t ap_ivmin[6] = { 0, 1, 2, 5, 10, 30 };

static char ap_ch(uint32_t v) { return v == 0 ? ' ' : v <= 10u ? (char)('0' + v - 1u) : (char)('A' + v - 11u); }
static void ap_unpack(char *o)
{
    uint32_t v = ap_call, r;
    for (int32_t i = 5; i >= 0; i--) {
        v = udiv(v, 37, &r);
        o[i] = ap_ch(r);
    }
    o[6] = 0;
}
static uint32_t ap_pack(const char *c)
{
    uint32_t v = 0;
    for (uint32_t i = 0; i < 6; i++) {
        uint32_t d = c[i] >= 'A' && c[i] <= 'Z' ? (uint32_t)(c[i] - 'A') + 11u : c[i] >= '0' && c[i] <= '9' ? (uint32_t)(c[i] - '0') + 1u : 0;
        v = v * 37u + d;
    }
    return v;
}

/* bit timing from the SysTick counter: 96 MHz, 80000 ticks a bit */
static uint32_t ap_t, ap_ones, ap_tone;
static void ap_wait_bit(void)
{
    uint32_t left = 80000u;
    while (left) {
        uint32_t now = SYST_CVR, d = ap_t >= now ? ap_t - now : ap_t + 96000u - now;
        if (d >= left) {
            ap_t = ap_t >= left ? ap_t - left : ap_t + 96000u - left;
            return;
        }
        left -= d;
        ap_t = now;
    }
}
static void ap_bit(uint32_t b)                    /* NRZI: a 0 changes the tone, a 1 keeps it */
{
    if (!b)
        ap_tone ^= 1u;
    rf_write(0x71, ap_tone ? 22714u : 12389u);
    ap_wait_bit();
}
static void ap_byte(uint32_t v, uint32_t stuff)
{
    for (uint32_t i = 0; i < 8; i++, v >>= 1) {
        ap_bit(v & 1u);
        if (!stuff)
            ap_ones = 0;
        else if (v & 1u) {
            if (++ap_ones == 5u) {
                ap_bit(0);
                ap_ones = 0;
            }
        } else
            ap_ones = 0;
    }
}

static uint32_t ap_frame(uint8_t *f)
{
    static const char dst[] = "APZUV3", p1[] = "WIDE1 ", p2[] = "WIDE2 ";
    char call[7];
    uint32_t n = 0, r, lat, lon, d, m;
    ap_unpack(call);
    for (uint32_t i = 0; i < 6; i++) f[n++] = (uint8_t)(dst[i] << 1);
    f[n++] = 0x60;
    for (uint32_t i = 0; i < 6; i++) f[n++] = (uint8_t)((call[i] ? call[i] : ' ') << 1);
    f[n++] = (uint8_t)(0x60 | (ap_ssid << 1));
    for (uint32_t i = 0; i < 6; i++) f[n++] = (uint8_t)(p1[i] << 1);
    f[n++] = 0x60 | (1u << 1);
    for (uint32_t i = 0; i < 6; i++) f[n++] = (uint8_t)(p2[i] << 1);
    f[n++] = 0x60 | (1u << 1) | 1u;
    f[n++] = 0x03;
    f[n++] = 0xF0;
    /* "!DDMM.mmN/DDDMM.mmW[UV-32" */
    lat = (uint32_t)(g_lati < 0 ? -g_lati : g_lati);
    lon = (uint32_t)(g_loni < 0 ? -g_loni : g_loni);
    f[n++] = '!';
    d = udiv(lat, 600000, &r); m = udiv(r, 100, &r);
    f[n++] = (uint8_t)('0' + udiv(d, 10, &r)); f[n++] = (uint8_t)('0' + r);
    f[n++] = (uint8_t)('0' + udiv(m, 1000, &r)); m = r; f[n++] = (uint8_t)('0' + udiv(m, 100, &r)); m = r;
    f[n++] = '.'; f[n++] = (uint8_t)('0' + udiv(m, 10, &r)); f[n++] = (uint8_t)('0' + r);
    f[n++] = g_lati < 0 ? 'S' : 'N';
    f[n++] = '/';
    d = udiv(lon, 600000, &r); m = udiv(r, 100, &r);
    f[n++] = (uint8_t)('0' + udiv(d, 100, &r)); f[n++] = (uint8_t)('0' + udiv(r, 10, &r)); f[n++] = (uint8_t)('0' + r);
    f[n++] = (uint8_t)('0' + udiv(m, 1000, &r)); m = r; f[n++] = (uint8_t)('0' + udiv(m, 100, &r)); m = r;
    f[n++] = '.'; f[n++] = (uint8_t)('0' + udiv(m, 10, &r)); f[n++] = (uint8_t)('0' + r);
    f[n++] = g_loni < 0 ? 'W' : 'E';
    f[n++] = '[';
    for (const char *c = "UV-32 open fw"; *c; c++) f[n++] = (uint8_t)*c;
    {                                              /* X.25 check, sent low byte first */
        uint32_t crc = 0xFFFFu;
        for (uint32_t i = 0; i < n; i++) {
            crc ^= f[i];
            for (uint32_t k = 0; k < 8; k++)
                crc = (crc & 1u) ? (crc >> 1) ^ 0x8408u : crc >> 1;
        }
        crc ^= 0xFFFFu;
        f[n++] = (uint8_t)crc;
        f[n++] = (uint8_t)(crc >> 8);
    }
    return n;
}

static uint32_t ap_send(void)
{
    uint8_t f[96];
    uint32_t n, save_f = freq, save_m = mode, r50;
    if (!g_fix || !ap_call)
        return 0;
    n = ap_frame(f);
    freq = AP_F;
    mode = M_VFO;
    if (!tx_ok()) {
        freq = save_f; mode = save_m;
        return 0;
    }
    tx_plain_ = 1;
    tx_start();
    tx_plain_ = 0;
    r50 = rf_read(0x50);                           /* put back afterwards: it also sets the microphone path */
    rf_write(0x50, 0xBB20);                        /* microphone off while the tones go out */
    rf_write(0x70, 0xC200);                        /* tone 1 on, gain 66 */
    rf_write(0x71, 12389);
    rf_write(0x50, 0x3B20);
    delay_ms(20);
    ap_tone = 0;
    ap_ones = 0;
    ap_t = SYST_CVR;
    for (uint32_t i = 0; i < 45; i++)              /* about 300 ms of flags first */
        ap_byte(0x7E, 0);
    for (uint32_t i = 0; i < n; i++)
        ap_byte(f[i], 1);
    for (uint32_t i = 0; i < 3; i++)
        ap_byte(0x7E, 0);
    rf_write(0x70, 0x0000);
    rf_write(0x50, r50);
    tx_stop();
    freq = save_f;
    mode = save_m;
    rf_tune();
    ap_last = up_s;
    ap_sent++;
    return 1;
}

static void ap_draw(void)
{
    char c[7];
    uint32_t r;
    tool_bar("APRS");
    ap_unpack(c);
    ln_clear(21);
    ln_str(0, "Call ");
    if (ap_edit)
        for (uint32_t i = 0; i < 6; i++) ln[5 + i] = ap_buf[i] ? ap_buf[i] : '_';
    else if (ap_call)
        ln_str(5, c);
    else
        ln_str(5, "not set");
    if (!ap_edit && ap_call) {
        ln_str(12, "-");
        ln_num(13, ap_ssid, 2, ' ');
    }
    text(&F_MED, 6, 40, ln, ap_edit ? C_ACCENT : C_TEXT, C_BG);
    ln_clear(21);
    ln_str(0, "Every ");
    if (ap_iv) { ln_num(6, ap_ivmin[ap_iv], 2, ' '); ln_str(9, "min"); } else ln_str(6, "off (OK sends)");
    text(&F_MED, 6, 70, ln, C_TEXT, C_BG);
    ln_clear(21);
    ln_str(0, g_fix ? "GPS fix" : gps_on ? "Waiting for GPS" : "GPS off");
    text(&F_MED, 6, 100, ln, g_fix ? C_GREEN : C_FREQ, C_BG);
    ln_clear(21);
    ln_str(0, "Sent ");
    ln_num(5, ap_sent, 3, ' ');
    if (ap_sent) {
        ln_str(9, "last");
        ln_num(14, udiv(up_s - ap_last, 60, &r), 3, ' ');
        ln_str(17, "min");
    }
    text(&F_MED, 6, 130, ln, C_TEXT, C_BG);
    freq_line(AP_F, 160, C_CYAN);
    text(&F_S8, 6, 196, ap_fn[ap_fi < 6u ? ap_fi : 0], C_DIM, C_BG);
    if (ap_edit) {
        hint(6, 250, "Keys type, * deletes");
        hint(6, 267, "OK: save   back: cancel");
    } else {
        hint(6, 216, "*: frequency (region)");
        hint(6, 233, "OK: send now  #: callsign");
        hint(6, 250, "P1 P2: SSID");
        hint(6, 267, "up/down: how often");
        hint(6, 284, "Transmits! Licence needed.");
    }
}

static void ap_open(void)
{
    if (mode == M_FM)
        set_mode(before_fm);
    in_menu = SCR_APRS;
    ap_edit = 0;
    if (!gps_on)
        gps_start();
    ap_draw();
}

static void ap_key(uint32_t k)
{
    uint32_t d = k < 20u ? digit_of[k] : 0xFFu;
    if (ap_edit) {
        uint32_t n = 0;
        while (n < 6u && ap_buf[n]) n++;
        if (k == K_BACK) ap_edit = 0;
        else if (k == K_OK) { ap_call = ap_pack(ap_buf); ap_edit = 0; }
        else if (k == K_STAR) { if (n) ap_buf[n - 1u] = 0; t_tapkey = 99; }
        else if (d <= 9u) {
            const char *set = d == 1u ? "1" : d == 0u ? "0" : t_taps[d];
            if (t_tapkey == d && n && t_tapleft) {
                char cur = ap_buf[n - 1u];
                uint32_t i = 0;
                while (set[i] && set[i] != cur) i++;
                ap_buf[n - 1u] = set[i] && set[i + 1u] ? set[i + 1u] : set[0];
            } else if (n < 6u) {
                ap_buf[n] = set[0];
            }
            t_tapkey = d;
            t_tapleft = 31;                        /* about a second to press the same key again */
        }
        ap_draw();
        return;
    }
    if (k == K_BACK)
        tool_close();
    else if (k == K_STAR) {
        ap_fi = (uint8_t)(ap_fi + 1u < 6u ? ap_fi + 1u : 0);
        ap_draw();
    } else if (k == K_HASH) {
        ap_unpack(ap_buf);
        for (int32_t i = 5; i >= 0 && ap_buf[i] == ' '; i--) ap_buf[i] = 0;
        if (!ap_call) ap_buf[0] = 0;
        ap_edit = 1;
        t_tapkey = 99;
        ap_draw();
    } else if (k == K_OK) {
        ln_clear(21);
        ln_str(0, !ap_call ? "Set a callsign first" : !g_fix ? "No GPS fix yet" : "Sending...");
        text(&F_MED, 6, 200, ln, C_ACCENT, C_BG);
        if (ap_send())
            ap_draw();
    } else if (k == K_P1 || k == K_P2) {
        ap_ssid = k == K_P2 ? (ap_ssid + 1u) & 15u : (ap_ssid + 15u) & 15u;
       
        ap_draw();
    } else if (k == K_UP || k == K_DOWN) {
        ap_iv = k == K_UP ? (ap_iv < 5u ? ap_iv + 1u : 0) : (ap_iv ? ap_iv - 1u : 5u);
       
        ap_draw();
    }
}

/* Called once a second from the main loop: the automatic beacon (needs the GPS on, for example "GPS: Always on"). */
static void ap_tick(void)
{
    if (t_tapleft > 30u) t_tapleft -= 30u; else t_tapleft = 0;
    if (ap_iv && ap_call && g_fix && !txing && !ptt && in_menu != SCR_TEXT && up_s - ap_last >= ap_ivmin[ap_iv] * 60u) {
        ap_send();
        if (in_menu == SCR_APRS) ap_draw();
    }
}

#if WX_PAGER
#include "pager_app.h"
#endif

/* ---- app launcher: two pages of tiles ------------------------------------------------------------- */
static uint32_t app_i;
#include "icons.h"
static const struct { char name[8]; uint16_t color; } apps[] = {           /* label, icon colour */
    {"RADIO", C_BLUE}, {"SCOPE", C_GREEN}, {"HUNT", C_ORNG}, {"SCAN", C_RED}, {"SONDE", C_CYAN}, {"DUAL", C_ORNG},
    {"FM", C_BLUE}, {"GPS", C_BLUE}, {"SETUP", C_DIM}, {"RANGE", C_PURP}, {"FLAPPY", C_GREEN}, {"WAYPT", C_GREEN},
    {"SNAKE", C_GREEN}, {"TEXT", C_PURP}, {"TETRIS", C_PURP}, {"DTMF", C_GREEN}, {"PACMAN", C_YEL},
    {"SAT", C_ORNG}, {"APRS", C_GREEN}, {"COMPASS", C_RED}, {"SMETER", C_YEL}, {"REPEAT", C_CYAN}, {"COUNTER", C_ORNG}, {"CLOCK", C_BLUE}, {"TOOLS", C_DIM}
#if WX_PAGER
    , {"PAGER", C_PURP}
#endif
};

static void draw_icon(uint32_t i, uint32_t x, uint32_t y, uint32_t fg, uint32_t bg)
{
    for (uint32_t row = 0; row < 24; row++) {
        uint32_t start = 0, on = 0;
        for (uint32_t c = 0; c <= 24; c++) {
            uint32_t bit = c < 24u && ((app_icons[i][row * 3u + (c >> 3)] >> (7u - (c & 7u))) & 1u);
            if (bit && !on) { start = c; on = 1; }
            if (!bit && on) { lcd_rect(x + start, y + row, c - start, 1, fg); on = 0; }
        }
    }
    (void)bg;
}
#define NAPPS (sizeof apps / sizeof apps[0])


/* iPhone-style springboard: 3 x 3 big icons a page, a dock of 4 (RADIO TEXT GPS SETUP) under them.
   app_i is a position: < NG on the grid (order[] gives the app), NG + k is dock slot k. */
#include "icons36.h"
#define APG 9u
static const uint8_t order0[] = {
    1, 2, 3, 21, 18, 17, 6, 5, 19, 20,
#if WX_PAGER
    25, /* Pager takes Tetris's place in this build. */
#endif
    16, 10,
#if !WX_PAGER
    14,
#endif
    12, 9, 11, 15, 22, 23, 24
};
/* 8.3: the grid holds only the apps the build keeps (no copy in memory: there is no room left there). */
static uint32_t vis(uint32_t i)                    /* app at visible place i (i = array size: the count) */
{
    uint32_t h = wxcfg()->hide, n = 0;
    if ((h & 0x1FFDE6Eu) == 0x1FFDE6Eu)             /* every grid app hidden: TOOLS stays */
        h &= ~(1u << 24);
    for (uint32_t k = 0; k < sizeof order0; k++)
        if (!((h >> order0[k]) & 1u)) {
            if (n == i)
                return order0[k];
            n++;
        }
    return n;
}
#define NG vis(sizeof order0)
static const uint8_t dock[4] = { 0, 13, 7, 8 };
static uint32_t app_pg;
static uint32_t app_page(uint32_t i)
{
    uint32_t r;
    return i >= NG ? app_pg : udiv(i, APG, &r);
}
static uint32_t app_of(uint32_t i)
{
    return i >= NG ? dock[i - NG] : vis(i);
}
static uint32_t bg_at(uint32_t y)
{
    return y >= 280u ? C_GROUP : y >= 22u && y < 107u ? C_WALL : C_BG;
}
static void draw_icon36(uint32_t i, uint32_t x, uint32_t y, uint32_t fg)
{
#if WX_PAGER
    if (i == 25u) {
        lcd_rect(x + 3u, y + 7u, 30, 22, fg);
        lcd_rect(x + 6u, y + 10u, 24, 11, C_PURP);
        lcd_rect(x + 20u, y + 24u, 8, 2, C_PURP);
        return;
    }
#endif
    for (uint32_t row = 0; row < 36; row++) {
        uint32_t start = 0, on = 0;
        for (uint32_t c = 0; c <= 36; c++) {
            uint32_t bit = c < 36u && ((app_icons36[i][row * 5u + (c >> 3)] >> (7u - (c & 7u))) & 1u);
            if (bit && !on) { start = c; on = 1; }
            if (!bit && on) { lcd_rect(x + start, y + row, c - start, 1, fg); on = 0; }
        }
    }
}

static void apps_tile(uint32_t i)
{
    uint32_t a = app_of(i), x, y, sz, r, row, pos, n, bg;
    if (i >= NG) {
        x = 30u + (i - NG) * 50u;
        y = 283;
        sz = 32;
    } else {
        udiv(i, APG, &pos);
        row = udiv(pos, 3, &r);
        x = 14u + r * 76u;
        y = 30u + row * 80u;
        sz = 58;
    }
    bg = bg_at(y);
    rcard(x - 3u, y - 3u, sz + 6u, sz + 6u, i == app_i ? C_TEXT : bg);   /* ring on the chosen one */
    rcard(x - 1u, y - 1u, sz + 2u, sz + 2u, bg);
    rcard(x, y, sz, sz, apps[a].color);
    if (i >= NG)
        draw_icon(a, x + 4u, y + 4u, C_TEXT, apps[a].color);
    else {
        draw_icon36(a, x + 11u, y + 11u, C_TEXT);
        n = slen(apps[a].name);
        text(&F_S8, x + 29u - n * 4u, y + sz + 3u, apps[a].name, C_TEXT, bg_at(y + sz + 3u));
    }
}

static void apps_draw(void)
{
    uint32_t r, pages = udiv(NG + APG - 1u, APG, &r), page = app_page(app_i);
    app_pg = page;
    lcd_clear();
    lcd_rect(0, 22, WIDTH, 85, C_WALL);
    status_top(mode == M_FM ? 0 : s_level());
    in_menu = SCR_APPS;
    for (uint32_t i = page * APG; i < page * APG + APG && i < NG; i++)
        apps_tile(i);
    for (uint32_t p = 0; p < pages; p++) {                             /* page dots */
        uint32_t x = 120u - pages * 7u + p * 14u + 3u, c = p == page ? C_TEXT : C_SEG;
        lcd_rect(x + 1u, 270, 6, 8, c);
        lcd_rect(x, 271, 8, 6, c);
    }
    rcard(18, 280, 204, 39, C_GROUP);                                   /* the dock */
    for (uint32_t k = 0; k < 4u; k++)
        apps_tile(NG + k);
}

static void apps_open(void)
{
    app_i = 0;
    in_menu = SCR_APPS;
    apps_draw();
}

static void apps_launch(uint32_t i)
{
    switch (i) {
    case 1: spec_open(0); break;
    case 2: hunt_open(); break;
    case 3:                                        /* scan from the home screen */
        if (mode == M_FM)
            set_mode(before_fm);
        scanning = 1;
        scan_hold = scan_wait = 0;
        home_draw();
        break;
    case 5:
        dual ^= 1u;
        dw_phase = dw_cnt = dw_hold = 0;
        home_draw();                               /* back home, where the DUAL pill shows it */
        ln_clear(21);
        ln_str(0, dual ? "Dual watch on" : "Dual watch off");
        name_put(C_ORNG);
        sq_note = 90;
        break;
    case 6:
        if (mode == M_FM)
            set_mode(before_fm);
        else {
            before_fm = mode;
            set_mode(M_FM);
        }
        home_draw();
        break;
    case 7: gps_open(); break;
    case 8:
        menu_i = menu_top = bt_sub = 0;
        in_menu = SCR_MENU;
        menu_draw();
        break;
    case 9: rg_open(); break;
    case 10: fl_open(); break;
    case 11: wp_open(); break;
    case 12: sn_open(); break;
    case 13: t_open(); break;
#if !WX_PAGER
    case 14: tr_open(); break;
#endif
    case 15: dt_open(); break;
    case 16: pm_open(); break;
    case 17: st_open(); break;
    case 18: ap_open(); break;
    case 19: gps_open(); gps_show(1); break;      /* compass: the GPS app's compass view */
    case 20: sm_open(); break;
    case 21: rp_open(); break;
    case 22: fc_open(); break;
    case 23: ck_open(); break;
    case 24: tl_open(); break;
#if WX_PAGER
    case 25: pager_open(); break;
#endif
    default: home_draw(); break;
    }
}

static void apps_pick(uint32_t i)
{
    uint32_t old = app_i, same = app_page(old) == app_page(i);
    app_i = i;
    if (same) {
        apps_tile(old);
        apps_tile(i);
    } else
        apps_draw();
}

static void apps_key(uint32_t k)
{
    uint32_t page = app_page(app_i), d = k < 20u ? digit_of[k] : 0xFFu;
    if (d == 0u)
        apps_pick((page + 1u) * APG < NG ? (page + 1u) * APG : 0);      /* 0: the next page */
    else if (d <= 9u) {
        if (page * APG + d - 1u < NG) {
            apps_pick(page * APG + d - 1u);
            apps_launch(app_of(app_i));
        }
    } else if (k == K_OK)
        apps_launch(app_of(app_i));
    else if (k == K_BACK)
        home_draw();
    else if (k == K_P2)
        apps_pick(app_i + 1u < NG + 4u ? app_i + 1u : 0);
    else if (k == K_P1)
        apps_pick(app_i ? app_i - 1u : NG + 3u);
    else if (k == K_DOWN && app_i < NG) {
        uint32_t r;
        udiv(app_i - page * APG, 3, &r);
        apps_pick(app_i + 3u < NG && app_page(app_i + 3u) == page ? app_i + 3u : NG + r);
    } else if (k == K_DOWN)                        /* 8.2: down from the dock: the next page (wraps) */
        apps_pick((page + 1u) * APG < NG ? (page + 1u) * APG : 0);
    else if (k == K_UP && app_i < NG && app_i < page * APG + 3u)  /* 8.2: up from the top row: the page before (wraps) */
        apps_pick(page ? (page - 1u) * APG : app_page(NG - 1u) * APG);
    else if (k == K_UP) {
        if (app_i >= NG) {
            uint32_t c = app_i - NG > 2u ? 2u : app_i - NG, t = page * APG + 6u + c;
            while (t >= NG && t >= page * APG + 3u)
                t -= 3u;
            if (t < NG)
                apps_pick(t);
        } else if (app_i >= page * APG + 3u)
            apps_pick(app_i - 3u);
    }
}

static void tn_step(uint32_t *p, uint32_t more, uint32_t dcs)
{
    uint32_t v = *p, lo = dcs ? 51u : 1u, hi = dcs ? 50u + NDCS : 50u;
    if (v < lo || v > hi)                          /* from Off (or the other kind): the first or the last */
        v = more ? lo : hi;
    else if (more)
        v = v < hi ? v + 1u : 0;
    else
        v = v > lo ? v - 1u : 0;
    *p = v;
}
static void tn_type(uint32_t *p, uint32_t k, uint32_t dcs)
{
    uint32_t hit = 0;
    tt_v = tt_v * 10u + digit_of[k];
    tt_n++;
    if (dcs && tt_n == 3u)                         /* a DCS code (its digits read as a decimal number) */
        for (uint32_t i = 0; !hit && i < NDCS; i++) {
            uint32_t c = dcs_codes[i];
            if (((c >> 6) & 7u) * 100u + ((c >> 3) & 7u) * 10u + (c & 7u) == tt_v)
                hit = 51u + i;
        }
    for (uint32_t i = 0; !dcs && !hit && tt_n >= 3u && i < 50u; i++)
        if (tone_regs[i][0] == tt_v)               /* tenths of Hz */
            hit = i + 1u;
    if (hit) {
        *p = hit;
        tt_v = tt_n = 0;
    } else if (tt_n >= (dcs ? 3u : 4u))
        tt_v = tt_n = 0;
}
static void tn_sub_key(uint32_t k)
{
    uint32_t old = bt_si, dcs = bt_sub == 3u, *p = bt_si ? &vtone : &vrx;
    if (k == K_UP || k == K_DOWN) {
        bt_si = k == K_DOWN ? (bt_si + 1u < TN_ROWS ? bt_si + 1u : 0) : (bt_si ? bt_si - 1u : TN_ROWS - 1u);
        tt_v = tt_n = 0;
        tn_prow(old);
        tn_prow(bt_si);
        return;
    }
    if (k == K_BACK) {
        bt_sub = 0;
        tt_v = tt_n = 0;
        menu_draw();
        return;
    }
    if (bt_si >= 2u) {
        if (k != K_OK && k != K_P1 && k != K_P2 && k != K_HASH)
            return;
        if (bt_si == 2u)
            tsq ^= 1u;
        else {                                     /* auto detect off: forget what was found */
            at_off ^= 1u;
            at_tone = ad_code = 0;
        }
    } else if (k == K_HASH) {                      /* Off in one press */
        if (dcs ? *p > 50u : (*p && *p <= 50u))
            *p = 0;
        tt_v = tt_n = 0;
    } else if (k == K_OK || k == K_P1 || k == K_P2) {
        tn_step(p, k != K_P1, dcs);
        tt_v = tt_n = 0;
    } else if (digit_of[k] != 0xFFu)
        tn_type(p, k, dcs);
    else
        return;
    tn_prow(bt_si);
    if (mode != M_FM)
        rf_tune();
}

static void bt_sub_key(uint32_t k)
{
    uint32_t old = bt_si;
    if (k == K_UP || k == K_DOWN) {
        bt_si = k == K_DOWN ? (bt_si + 1u < BT_ROWS ? bt_si + 1u : 0) : (bt_si ? bt_si - 1u : BT_ROWS - 1u);
        bt_prow(old);
        bt_prow(bt_si);
    } else if (k == K_BACK) {
        bt_sub = 0;
        menu_draw();
    } else if (k == K_OK || k == K_P1 || k == K_P2) {
        if (bt_si == 0u) {                         /* on / off */
            bt_on ^= 1u;
            if (!bt_on && bt_link)
                bt_route(0);
            bt_power();
            status_top(0);
            bt_prow(0);
            bt_prow(1);
        } else if (bt_si == 3u) {                  /* the live check of the chip */
            bt_check();
            bt_page_draw();
        }
    }
}

/* ---- battery saver -----------------------------------------------------------------------------------
   After ten quiet seconds on the home screen the radio chip sleeps, the factory's own way (its routine
   0x0800E078: register 0x30 = 0, 0x37 = 0x1D00), for 300 ms at a time, and wakes (0x0800E090: 0x37 = 0x9D1F,
   then the normal receive set-up) for about 90 ms to look for a signal. A key, the knob, the talk button,
   the computer or a signal end the naps at once. The price: up to the first third of a second of a call is
   lost, and a text sent to this radio may need its second try. Settings > Saver (off unless switched on).
   The chip is the largest steady load after the screen light; how much this saves is not measured. */
#define PS_IDLE 500u                               /* looks of 20 ms: ten seconds */
#define PS_NAP  15u
#define PS_WIN  2u
static void wx_end(void);
static void ps_wake(void)
{
    rf_write(0x37, cp4819 ? 0x1D0Fu : 0x9D1Fu);
    delay_ms(8);
    rf_tune();
    ps_sleep = 0;
    ps_skip = 1;                                   /* the first look after waking is left out: readings settle */
    ps_win = sq_fac ? PS_WIN + 2u : PS_WIN;
    ps_looked = 0;
}
static void ps_kick(void)                          /* something happened: fully awake, and for a while */
{
    ps_idle = 0;
    if (wx_ph)
        wx_end();
    if (ps_sleep)
        ps_wake();
}
static void ps_step(void)                          /* after every look at the signal */
{
    if (saver_off || is_open || mon || !sql || scanning || in_menu != SCR_HOME || bt_link || ptt || nentry || nb_left
        || wx_alarm || t_reply_due || t_rxact || t_say_due || t_join_act || (freq >= 10800000u && freq < 11800000u)) {   /* 8.0h: awake for the VOR ident */
        ps_idle = 0;
        return;
    }
    if (dw_phase || wx_ph)
        return;
    if (hi || (sq_fac && rssi >= sq_op)) {         /* something may be there: up for half a second more at least */
        if (ps_idle > PS_IDLE - 25u)
            ps_idle = PS_IDLE - 25u;
        return;
    }
    if (ps_idle < PS_IDLE) {
        ps_idle++;
        return;
    }
    if (ps_win) {
        ps_win--;
        return;
    }
    if (dual && !ps_looked) {                      /* dual watch: one look at the other side before every nap */
        ps_looked = 1;
        dw_hold = 0;
        dw_cnt = 14;
        return;
    }
    t_bg_stop();
    rf_write(0x30, 0x0000);
    rf_write(0x37, 0x1D00);
    ps_sleep = PS_NAP;
}

/* ---- weather alert (experimental) --------------------------------------------------------------------
   Settings > WX alert. Every five quiet seconds on the home screen the radio takes a quarter-second look at
   the strongest of the seven NOAA weather channels (162.400 ... 162.550 MHz; chosen at the first look and
   again every half hour) with the chip's tone detector set to 1050 Hz, the tone that opens a weather alert
   (it lasts about ten seconds). The chip finds 1050 Hz as four times a 262.5 Hz sub-tone: register 0x51 bit
   10 with the sub-tone set to 262.5 Hz (0x07 = 262.5 x 20.65), the way the UV-K5 firmware does it. NOT yet
   heard on a real alert. Found: the radio goes to that channel with the squelch open, chimes and says so
   until a key is pressed; the key brings back what was tuned before. */
#define WX_MIN 102u                                /* a weather station counts as heard from this reading up */
static void wx_end(void)
{
    wx_ph = 0;
    rf_tune();
}
static void wx_dismiss(void)
{
    wx_alarm = 0;
    mon = 0;
    ch = wx_back.ch;
    freq = wx_back.freq;
    wx_last = up_s + 60u;                          /* the same alert is not announced twice */
    set_mode(wx_back.mode);
}
static void wx_step(void)                          /* with every look at the signal */
{
    if (!wx_on || wx_alarm)
        return;
    if (!wx_ph) {
        if (is_open || mon || scanning || in_menu != SCR_HOME || dw_phase || ptt || nentry || nb_left
            || (int32_t)(up_s - wx_last) < 5)
            return;
        wx_last = up_s;
        t_bg_stop();
        wx_n = 0;
        if (!wx_f || up_s - wx_at >= 1800u) {      /* choose the channel: the strongest of the seven */
            wx_ph = 1;
            wx_best = 0;
            wx_f = 0;
            rf_hop(16240000u);
        } else {                                   /* the look */
            wx_ph = 2;
            wx_hits = 0;
            rf_hop(wx_f);
            rf_write(0x51, 0x944A);
            rf_write(0x07, 0x152C);
        }
        return;
    }
    wx_n++;
    if (wx_ph == 1u) {                             /* two looks a channel: 40 ms for the reading to settle */
        if (wx_n & 1u)
            return;
        uint32_t r = rf_read(0x67) & 0x1FFu, f = 16240000u + (wx_n / 2u - 1u) * 2500u;
        if (r > wx_best) {
            wx_best = r;
            wx_f = f;
        }
        if (wx_n < 14u) {
            rf_hop(f + 2500u);
            return;
        }
        wx_at = up_s;
        if (wx_best < WX_MIN) {                    /* none heard: try again in five minutes */
            wx_f = 0;
            wx_at = up_s - 1500u;
        }
        wx_end();
        return;
    }
    if ((rf_read(0x0C) & 0x0400u) && (rf_read(0x67) & 0x1FFu) >= WX_MIN)
        wx_hits++;
    else
        wx_hits = 0;
    if (wx_hits >= 3u) {                           /* the alert tone, three looks in a row */
        uint32_t c = chan_at(wx_f);
        wx_ph = 0;
        wx_back.mode = mode;
        wx_back.ch = ch;
        wx_back.freq = freq;
        bl_wake();
        msg_chime();
        msg_chime();
        wx_alarm = 1;
        mon = 1;
        if (c)
            ch = c - 1u;
        else
            freq = wx_f;
        set_mode(c ? M_CH : M_VFO);
    } else if (wx_n >= 12u)
        wx_end();
}

/* VOR ident (8.0h, experimental): tuned to 108-118 MHz on the home screen, the Morse identifier (1020 Hz,
   about 7 words a minute) is read from the chip's tone detector every 20 ms and shown when complete. */
static uint32_t ck_ok, ck_last, ck_t;
static uint32_t vo_t;                              /* when the tone last came or went (clock half-ms) */
static void vo_step(void)
{
    static const char mt[] = "??ETIANMSURWDKGOHVF?L?PJBXCYZQ??";
    uint32_t f = rxf(), on, ms;
    if (mode == M_FM || f < 10800000u || f >= 11800000u || !ck_ok) {
        vo_n = vo_code = 0;
        return;
    }
    on = (rf_read(0x0C) >> 10) & 1u;
    ms = (ck_t - vo_t) >> 1;
    if (on == vo_st) {
        uint32_t dot = vo_dot ? vo_dot * 10u : 100u;     /* 8.1c: timing from the station's own dots (a radio showed 90 ms dots, 300 ms dashes) */
        if (!on && ms >= dot * 2u && vo_code > 1u) {          /* the letter is done */
            if (vo_n < 7u)
                vo_txt[vo_n++] = vo_code < 32u ? mt[vo_code] : '?';
            vo_code = 0;
        } else if (!on && ms >= 1500u && vo_n) {                /* the ident is done */
            char b[16] = "VOR ident: ";
            for (uint32_t i = 0; i < vo_n && i < 4u; i++)
                b[11u + i] = vo_txt[i];
            vo_n = 0;
            vo_dot = (uint8_t)(vo_dot + (vo_dot >> 2) > 25u ? 25u : vo_dot + (vo_dot >> 2));   /* let it find the dot again */
            note(b);
        }
        return;
    }
    if (vo_st && ms >= 40u) {                                   /* a dot or a dash has ended */
        uint32_t dot = vo_dot ? vo_dot * 10u : 100u;
        if (ms < dot) {                                         /* a shorter one: the dot is this long */
            uint32_t r;
            vo_dot = (uint8_t)udiv(ms, 10, &r);
        }
        vo_code = (uint8_t)(((vo_code ? vo_code : 1u) << 1) | (ms > dot * 2u));
    }
    if (vo_code >= 64u)
        vo_code = 0;
    vo_st = (uint8_t)on;
    vo_t = ck_t;
}

/* DMR tag (8.1, experimental): a DMR handheld sends in 30 ms bursts with 30 ms gaps, so its signal level
   jumps up and down about 33 times a second; voice FM holds steady. Read every pass of the main loop (2-3 ms)
   while the squelch is open on home: 12 or more jumps of 12 dB in about 300 ms = DMR. */
static void dmr_step(void)
{
    uint32_t r;
    if (!is_open || in_menu != SCR_HOME || txing || mode == M_FM) {
        if (dmr_on) {
            dmr_on = 0;
            draw_info();
        }
        dmr_n = dmr_k = 0;
        return;
    }
    r = rf_read(0x67) & 0x1FFu;
    if (r + 24u < dmr_last || r > dmr_last + 24u)
        dmr_k++;
    dmr_last = (uint16_t)r;
    if (++dmr_n >= 110u) {
        uint32_t on = dmr_k >= 12u;
        if (on != dmr_on) {
            dmr_on = (uint8_t)on;
            draw_info();
        }
        dmr_n = dmr_k = 0;
    }
}

static void rev_toggle(void)                       /* hold Back: listen on the repeater's input */
{
    if (!rev && shifted() == freq) {
        note("No offset here");
        return;
    }
    rev ^= 1u;
    rf_tune();
    draw_status();
    draw_freq();
    draw_info();
    note(rev ? "Reverse on" : "Reverse off");
}

static void sk_put(uint32_t i, uint32_t on)
{
    volatile const uint16_t *pg = (volatile const uint16_t *)OF_PAGE;
    uint32_t w = pg[511] == OF_MAGIC ? pg[SK_WORD + (i >> 4)] : 0xFFFFu;
    if (i >= 208u)                                 /* 8.4: marks for the first 208 channels only */
        return;
    of_put(SK_WORD + (i >> 4), on ? w & ~(1u << (i & 15u)) : w | (1u << (i & 15u)));
}

/* ---- clock (8.0): a stopwatch and a countdown timer that rings, kept by timer 2 (2000 counts a
   second, measured against the 1 ms SysTick at start, so it does not depend on the main loop's pace).
   Both keep going when the app is closed; the timer rings anywhere, any key stops it. */
static uint32_t sw_run, sw_from, sw_acc, tm_min, tm_run, tm_end, tm_left, ck_next, ck_rings, ck_tb;
/* 8.0b: timer 2 was not there on this radio. Each general timer is tried in turn (2, 3, 14, 16, 17:
   clock-enable register and bit with it); the first that counts at a believable speed keeps the time.
   What each one counted in 20 ms is kept for the clock app to show when none works. */
static const uint32_t ck_tims[5][3] = { { 0x40000000u, 0x4002101Cu, 0 }, { 0x40000400u, 0x4002101Cu, 1 }, { 0x40002000u, 0x4002101Cu, 8 },
                                        { 0x40014400u, 0x40021018u, 17 }, { 0x40014800u, 0x40021018u, 18 } };
static void ck_init(void)
{
    uint32_t a, d;
    tm_min = 5;
    for (uint32_t i = 0; i < 5u && !ck_ok; i++) {
        uint32_t tb = ck_tims[i][0];
        R32(ck_tims[i][1]) |= 1u << ck_tims[i][2];  /* its clock */
        R32(tb + 0x28) = 63;                       /* the timer clock / 64, measured over 20 ms */
        R32(tb + 0x2C) = 0xFFFFu;
        R32(tb + 0x14) = 1;
        R32(tb + 0x00) = 1;
        (void)SYST_CSR;
        while (!(SYST_CSR & 0x10000u))
            ;
        a = R32(tb + 0x24);
        for (d = 0; d < 20u; d++)
            while (!(SYST_CSR & 0x10000u))
                ;
        d = (R32(tb + 0x24) - a) & 0xFFFFu;
        R32(tb + 0x00) = 0;
        if (d < 2500u || d > 40000u)               /* not counting (or a strange clock): the next one */
            continue;
        R32(tb + 0x28) = udiv(d * 8u + 2u, 5, &a) - 1u;    /* 2000 counts a second */
        R32(tb + 0x14) = 1;
        R32(tb + 0x00) = 1;
        ck_tb = tb;
        ck_last = R32(tb + 0x24) & 0xFFFFu;
        ck_ok = 1;
    }
}
static void ck_poll(void)
{
    uint32_t c;
    if (!ck_ok)
        return;
    c = R32(ck_tb + 0x24) & 0xFFFFu;
    ck_t += (c - ck_last) & 0xFFFFu;               /* half milliseconds since start */
    ck_last = c;
    if (tm_run && (int32_t)(ck_t - tm_end) >= 0) {
        tm_run = 0;
        tm_left = 0;
        ck_ring = 1;
        ck_rings = 0;
        ck_next = ck_t;
        bl_wake();
        note("Timer done");
    }
    if (ck_ring && !txing && !ptt && (int32_t)(ck_t - ck_next) >= 0) {
        msg_chime();
        ck_next = ck_t + 3000u;
        if (++ck_rings >= 20u)                     /* about a minute, then it gives up */
            ck_ring = 0;
    }
}
static void ck_fmt(uint32_t t, uint32_t tenths)     /* half ms -> "mm:ss.t" (or "h:mm:ss") into ln */
{
    uint32_t r, s = udiv(t, 2000, &r), m = udiv(s, 60, &s), h = udiv(m, 60, &m);
    ln_clear(7);                                   /* always 7 wide, so a redraw covers the last one */
    if (h || !tenths) {                            /* the timer always h:mm:ss (up to 1:39:00) */
        ln_num(0, h, 1, ' ');
        ln[1] = ':';
        ln_num(2, m, 2, '0');
        ln[4] = ':';
        ln_num(5, s, 2, '0');
    } else {
        ln_num(0, m, 2, '0');
        ln[2] = ':';
        ln_num(3, s, 2, '0');
        if (tenths) {
            ln[5] = '.';
            ln[6] = (char)('0' + udiv(r, 200, &r));
        }
    }
}
static void ck_big(uint32_t y, uint32_t color)      /* ln in the big font, which has no colon: the digits are drawn
                                                       around the colon cells and the dots put in those (no flicker) */
{
    uint32_t n = 0, x0, st = 0;
    while (ln[n]) n++;
    x0 = (240u - n * 28u) >> 1;
    for (uint32_t i = 0; i <= n; i++)
        if (i == n || ln[i] == ':') {
            uint32_t c = (uint8_t)ln[i];
            ln[i] = 0;
            if (i > st)
                text(&F_BIG, x0 + st * 28u, y, ln + st, color, C_BG);
            if (c == ':') {
                lcd_rect(x0 + i * 28u, y, 28, 52, C_BG);    /* a digit may have been here (h:mm:ss) */
                lcd_rect(x0 + i * 28u + 11u, y + 16u, 6, 6, color);
                lcd_rect(x0 + i * 28u + 11u, y + 34u, 6, 6, color);
            }
            st = i + 1u;
        }
}
static void ck_draw(void)
{
    if (!ck_ok) {                                  /* what each timer counted in 20 ms, for working out why */
        text_c(&F_MED, 100, "No timer on this chip", C_RED, C_BG);
        return;
    }
    ck_fmt(sw_acc + (sw_run ? ck_t - sw_from : 0), 1);
    ck_big(66, sw_run ? C_GREEN : C_TEXT);
    ck_fmt(tm_run ? (int32_t)(tm_end - ck_t) > 0 ? tm_end - ck_t : 0 : tm_left ? tm_left : tm_min * 120000u, 0);
    ck_big(176, tm_run ? C_ORNG : C_TEXT);
}
static void ck_open(void)
{
    in_menu = SCR_CLK;
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, "Clock", C_TEXT, C_BG);
    text_c(&F_S8, 48, "Stopwatch", C_DIM, C_BG);
    text_c(&F_S8, 124, "OK: start/stop   *: reset", C_DIM, C_BG);
    text_c(&F_S8, 158, "Timer", C_DIM, C_BG);
    text_c(&F_S8, 234, "#: start/stop  Up/Down: minutes", C_DIM, C_BG);
    text_c(&F_S8, 252, "P1: reset", C_DIM, C_BG);
    text_c(&F_S8, 284, "back: leave (both keep going)", C_DIM, C_BG);
    ck_draw();
}
static void ck_key(uint32_t k)
{
    if (k == K_OK) {                               /* stopwatch */
        if (sw_run)
            sw_acc += ck_t - sw_from;
        else
            sw_from = ck_t;
        sw_run ^= 1u;
    } else if (k == K_STAR && !sw_run)
        sw_acc = 0;
    else if (k == K_HASH) {                        /* timer */
        if (tm_run) {
            tm_left = tm_end - ck_t;
            tm_run = 0;
        } else {
            tm_end = ck_t + (tm_left ? tm_left : tm_min * 120000u);
            tm_run = 1;
        }
    } else if ((k == K_UP || k == K_DOWN) && !tm_run) {
        tm_min = k == K_UP ? (tm_min < 99u ? tm_min + 1u : 99u) : (tm_min > 1u ? tm_min - 1u : 1u);   /* stops at 1 and 99 */
        tm_left = 0;
    } else if (k == K_P1) {                        /* reset: stopped, back to 5:00, even while it runs */
        tm_run = tm_left = 0;
        tm_min = 5;
    }
    else if (k == K_BACK) {
        tool_close();
        return;
    }
    ck_draw();
}

/* ---- frequency counter (8.0, a test of the chip): the radio chip's own counter, as the open UV-K5
   firmware uses it (0x32 = 0x0245 on, 0x0244 off; the answer in 0x0D / 0x0E in 10 Hz steps, 0x0D bit 15
   set while it is still counting). A radio keyed up close is read without knowing where it is. Whether
   this chip has the counter is what this app finds out; the raw words are shown underneath. */
static uint32_t fc_last, fc_same, fc_n;
static void fc_show(uint32_t v)
{
    uint32_t r, m = udiv(v, 100000, &r);           /* v: 10 Hz steps */
    ln_clear(8);                                   /* 146.5200: eight big characters fit the screen */
    ln_num(0, m, 3, ' ');
    ln[3] = '.';
    ln_num(4, udiv(r, 10, &r), 4, '0');
    text_c(&F_BIG, 110, ln, fc_same >= 2u ? C_GREEN : C_DIM, C_BG);   /* always 9 wide: drawn over, no flicker */
}
static void fc_update(void)
{
    uint32_t hi = rf_read(0x0D), lo = rf_read_up(0x0E);
    ln_clear(26);
    ln_str(0, "0D ");
    ln_str(9, "0E ");
    for (uint32_t i = 0; i < 4u; i++) {
        ln[6 - i] = "0123456789ABCDEF"[(hi >> (4 * i)) & 15u];
        ln[15 - i] = "0123456789ABCDEF"[(lo >> (4 * i)) & 15u];
    }
    text_c(&F_S8, 200, ln, C_DIM, C_BG);
    if (hi & 0x8000u)                              /* still counting */
        return;
    {
        uint32_t v = ((hi & 0x7FFu) << 16) | lo;
        uint32_t d = v > fc_last ? v - fc_last : fc_last - v;
        fc_same = v && d < 300u ? fc_same + 1u : 0;     /* within 3 kHz of the last answer */
        fc_last = v;
        fc_n++;
        if (v >= 1800000u && v <= 60000000u)       /* 18 to 600 MHz: worth showing */
            fc_show(v);
        if (!fc_same && !(fc_n & 3u)) {            /* 8.5: nothing steady for four counts: the other receive path.
                                                      The radio has a VHF and a UHF input filter (PC0 / PC3) and only
                                                      the one for the band it is tuned to was open, so a radio keyed
                                                      on 70 cm or GMRS never locked while this one sat on 2 m. */
            uint32_t a = R32(GPIOC + ODR) & RX_A;
            R32(GPIOC + BRR) = RX_A | RX_B;
            R32(GPIOC + BSRR) = a ? RX_B : RX_A;
        }
    }
    rf_write(0x32, 0x0244);                        /* and count again */
    rf_write(0x32, 0x0245);
}
static void fc_open(void)
{
    in_menu = SCR_FC;
    fc_last = fc_same = fc_n = 0;
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, "Counter", C_TEXT, C_BG);
    text_c(&F_S8, 70, "Key up a radio close by", C_DIM, C_BG);
    text_c(&F_BIG, 110, "---.----", C_DIM, C_BG);
    text_c(&F_S8, 160, "MHz   green: steady", C_DIM, C_BG);
    text_c(&F_S8, 240, "OK when green: copy it", C_DIM, C_BG);
    text_c(&F_S8, 280, "back: leave", C_DIM, C_BG);
    rf_write(0x32, 0x0245);
}

static uint32_t hw_save[5];                       /* port A mode, pulls, levels, speed, alternate functions before the chip was woken */
static void hw_release(void)
{
    if (!xf_ok)
        return;
    xf_cs(1);                                     /* deep power-down, the way it was found asleep */
    xf_byte(0xB9);
    xf_cs(0);
    R32(SPI1_BASE + 0x00) = 0;
    R32(0x40021018u) &= ~(1u << 12);              /* SPI1 clock off */
    R32(GPIOA + 0x14) = (R32(GPIOA + 0x14) & ~((0xFu << 5) | (1u << 15))) | (hw_save[2] & ((0xFu << 5) | (1u << 15)));
    R32(GPIOA + 0x20) = (R32(GPIOA + 0x20) & ~(0xFFFu << 20)) | (hw_save[4] & (0xFFFu << 20));
    R32(GPIOA + 0x08) = (R32(GPIOA + 0x08) & ~((0xFFu << 10) | (3u << 30))) | (hw_save[3] & ((0xFFu << 10) | (3u << 30)));
    R32(GPIOA + 0x0C) = (R32(GPIOA + 0x0C) & ~((0xFFu << 10) | (3u << 30))) | (hw_save[1] & ((0xFFu << 10) | (3u << 30)));
    R32(GPIOA + 0x00) = (R32(GPIOA + 0x00) & ~((0xFFu << 10) | (3u << 30))) | (hw_save[0] & ((0xFFu << 10) | (3u << 30)));
    xf_ok = 0;
}

/* ---- TOOLS (8.1) ---------------------------------------------------------------------------------- */
static uint32_t xf_wake(void)                       /* 1 if this call woke the memory chip (and so must put it back) */
{
    if (xf_ok)
        return 0;
    hw_save[0] = R32(GPIOA + 0x00); hw_save[1] = R32(GPIOA + 0x0C); hw_save[2] = R32(GPIOA + 0x14);
    hw_save[3] = R32(GPIOA + 0x08); hw_save[4] = R32(GPIOA + 0x20);
    xf_dead = 0;
    xf_init();
    return 1;
}

/* 8.4: the channel list in the memory chip (see CHX_BASE) */
static void xw_copy(uint32_t to);
static uint32_t ch_mkkey(const Chan *c)             /* 12 bits of the frequency, the zone above them; 0: an empty place */
{
    uint32_t r, k;
    if (!c->f || c->f == 0xFFFFFFFFu)
        return 0;
    k = (udiv(c->f, 125, &r) & 0xFFFu) | ((c->zone & 15u) << 12);
    return k ? k : 1u;
}
static void chx_init(void)
{
    uint32_t h[3], woke = xf_wake(), n;
    uint8_t *b = (uint8_t *)0x20003300u;
    xf_read(0xF216u, (uint8_t *)h, 1);              /* the crystal trim (see rf_freq) */
    if ((uint8_t)h[0] <= 16u && !xf_dead)
        xt_x = (uint8_t)(h[0] ^ 8u);
    xf_read(JRN_SEC, (uint8_t *)h, 8);              /* 8.5: a change to the list that the power cut short: finish it */
    if (h[0] == 0x4C4E524Au && h[1] >= PIC_BASE && h[1] < 0x200000u && !(h[1] & 0xFFFu) && !xf_dead)
        xw_copy(h[1]);
    xf_read(CHX_BASE, (uint8_t *)h, 8);
    n = h[0] == 0x42584843u && h[1] >= 1u && h[1] <= CHX_MAX ? h[1] : 0;
    for (uint32_t i = 0; i < n; i++)
        CHX_KEY[i] = (uint16_t)ch_mkkey(xr(CHX_BASE + 16u + i * 28u, 28, 3));
    for (uint32_t k = 0; k < 5u; k++)
        CHX_TAG[k] = 0;
    xf_read(RPX_BASE, (uint8_t *)h, 8);             /* 8.5: repeaters, satellites, Studio */
    rp_n = h[0] == 0x42585052u && h[1] <= RPX_MAX ? (uint16_t)h[1] : 0;
    xf_read(SAX_BASE, (uint8_t *)h, 12);
    st_np = st_ns = stu_fl = 0;
    if (h[0] == 0x42584153u && (h[2] & 0xFFFFu) <= SAT_PASSES && (h[2] >> 16) <= 16u) {
        st_np = (uint16_t)h[2];
        st_ns = (uint8_t)(h[2] >> 16);
    }
    xf_read(STU_BASE, b, 0xDA);
    if (b[0] == 'W' && b[1] == 'X' && b[2] == 'S' && b[3] == 'T' && b[4] == 1u && crc16x(b, 0xD8) == (b[0xD8] | (uint32_t)b[0xD9] << 8)) {
        stu_fl = b[5] | 0x80u;                     /* bit 7: there is a Studio block */
        stu_id = b[6];
        stu_nj = b[7] <= 16u ? b[7] : 0;
        stu_nr = b[8] <= 8u ? b[8] : 0;
        stu_nc = b[9] <= 8u ? b[9] : 0;
        for (uint32_t k = 0; k < 4u; k++)
            stu_key[k] = b[10u + k];
    }
    if (woke)
        hw_release();
    chx_n = (uint16_t)n;
    if (xf_dead)
        chx_n = rp_n = st_np = stu_fl = 0;
}
static uint32_t lum(uint32_t c)                     /* how bright a colour is: 0 (black) to 439 (white) */
{
    return (c >> 11) * 3u + ((c >> 5) & 63u) * 5u + (c & 31u);
}
static void pal_load(void)                          /* the colours: the built-in ones with the chosen accent, or Studio's */
{
    if (theme == THEME_AU_LIGHT) {
        /* Original WaveX AU light palette, in upstream palette order. */
        static const uint16_t light[PAL_N] = {
            0xD6FD, 0x1082, 0xFFFF, 0x18C3, 0x5AEB, 0x0418,
            0x0360, 0xB800, 0x0418, 0x0418, 0x8BA0, 0xA57B,
            0xA340, 0x5813, 0xBDFB, 0xC67B, 0xA5FB, 0x0418
        };
        for (uint32_t i = 0; i < PAL_N; i++)
            pal[i] = light[i];
        return;
    }
    if (theme == 5u && (stu_fl & 1u)) {
        uint32_t a, b;
        for (uint32_t i = 0; i < PAL_N; i += 9u) {
            const uint16_t *c = xr(STU_BASE + 0x10u + i * 2u, 18, 0);
            for (uint32_t k = 0; k < 9u; k++)
                pal[i + k] = c[k];
        }
        a = lum(pal[3]);
        b = lum(pal[0]);
        if ((a > b ? a - b : b - a) >= 100u)       /* text that can be read on its background */
            return;
    }
    for (uint32_t i = 0; i < PAL_N - 1u; i++)
        pal[i] = pal0[i];
    pal[PAL_N - 1u] = themes[theme < 5u ? theme : 0];
}
static const Chan *chp(uint32_t i)
{
    uint32_t b, k, woke;
    if (!chx_n)
        return &chtab()->c[i < CH_MAX ? i : 0];
    if (i >= chx_n)
        i = 0;
    b = (i >> 4) + 1u;
    for (k = 0; k < 4u; k++)
        if (CHX_TAG[k] == b)
            return &CHX_BLK[k * 16u + (i & 15u)];
    k = CHX_TAG[4]++ & 3u;
    woke = xf_wake();
    xf_read(CHX_BASE + 16u + (b - 1u) * 448u, (uint8_t *)&CHX_BLK[k * 16u], 448);
    if (woke)
        hw_release();
    CHX_TAG[k] = (uint16_t)b;
    return &CHX_BLK[k * 16u + (i & 15u)];
}

/* Heard log: every signal that held the squelch open for a second or more, kept in the memory chip: 64 KB at
   0x170000 (free, see vc_free), 4096 entries of 16 bytes, the oldest 4 KB sector wiped when the log comes round
   to it. The chip is woken for each write and put back into deep power-down at once: left awake it stops the
   power switch working. (From 8.0c, where it was an app of its own.) */
#define HL_BASE 0x170000u
#define HL_N 4096u
struct hl_e { uint16_t seq, dur; uint32_t f, utc; uint16_t rssi, tag; };   /* tag 0x4C48 */
static uint32_t hl_t0, hl_f;
static uint16_t hl_next, hl_seq, hl_top;
static uint8_t hl_known, hl_was;
static void hl_get(uint32_t slot, struct hl_e *e)
{
    xf_read(HL_BASE + slot * 16u, (uint8_t *)e, 16);
}
static void hl_find(void)                           /* where the next entry goes: after the newest */
{
    struct hl_e e;
    uint32_t best = 0xFFFFFFFFu, bs = 0, s, i;
    for (s = 0; s < HL_N; s += 256u) {
        hl_get(s, &e);
        if (e.tag == 0x4C48u && (best == 0xFFFFFFFFu || (int16_t)(e.seq - (uint16_t)best) > 0)) {
            best = e.seq;
            bs = s;
        }
    }
    hl_known = 1;
    if (best == 0xFFFFFFFFu) {
        hl_next = hl_seq = 0;
        return;
    }
    for (i = bs; i < bs + 256u; i++) {
        hl_get(i, &e);
        if (e.tag != 0x4C48u)
            break;
        hl_seq = (uint16_t)(e.seq + 1u);
    }
    hl_next = (uint16_t)(i >= HL_N ? 0 : i);
}
static void hl_add(uint32_t dur)
{
    uint32_t woke = xf_wake(), a;
    struct hl_e e;
    if (!hl_known)
        hl_find();
    a = HL_BASE + hl_next * 16u;
    if (!(a & 0xFFFu)) {                           /* a new sector: wipe it first (the oldest entries go) */
        xf_wren();
        xf_cs(1); xf_byte(0x20); xf_byte(a >> 16); xf_byte(a >> 8); xf_byte(a); xf_cs(0);
        xf_wait(600);
    }
    e.seq = hl_seq;
    e.dur = (uint16_t)(dur > 0xFFFFu ? 0xFFFFu : dur);
    e.f = hl_f;
    e.utc = utc_now();
    e.rssi = hl_pk;
    e.tag = 0x4C48u;
    xf_wren();
    xf_cs(1); xf_byte(0x02); xf_byte(a >> 16); xf_byte(a >> 8); xf_byte(a);
    for (uint32_t i = 0; i < 16u; i++)
        xf_byte(((uint8_t *)&e)[i]);
    xf_cs(0);
    xf_wait(20);
    hl_seq++;
    hl_next = (uint16_t)(hl_next + 1u >= HL_N ? 0 : hl_next + 1u);
    if (woke)
        hw_release();
}
static void hl_draw(void);
static void hl_heard(uint32_t open)                 /* from listen(): the squelch opens or shuts */
{
    if (open) {
        hl_t0 = up_s;
        hl_f = sql && !mon && mode != M_FM ? freq : 0;
        hl_pk = (uint16_t)rssi;
    } else if (hl_f && up_s - hl_t0 >= 1u) {
        hl_add(up_s - hl_t0);
        hl_f = 0;
        if (in_menu == SCR_LOG) {
            hl_top = 0;
            hl_draw();
        }
    }
}
static void hl_draw(void)
{
    struct hl_e e;
    uint32_t y = 52, r, m, n = 0;
    lcd_rect(0, 48, WIDTH, 226, C_BG);
    for (uint32_t i = 0; i < 9u; i++, y += 24u) {
        uint32_t slot = hl_next + HL_N * 2u - 1u - hl_top - i;
        udiv(slot, HL_N, &slot);
        hl_get(slot, &e);
        if (e.tag != 0x4C48u || e.f < 1000000u || e.f > 190000000u)
            break;
        ln_clear(21);
        m = udiv(e.f, 100000, &r);
        ln_num(0, m, m >= 1000u ? 4u : 3u, ' ');
        ln[m >= 1000u ? 4 : 3] = '.';
        ln_num(m >= 1000u ? 5u : 4u, udiv(r, m >= 1000u ? 100 : 10, &m), m >= 1000u ? 3u : 4u, '0');
        if (e.utc) {                               /* local time, hh:mm */
            uint32_t t = e.utc + tz12 * 3600u + us_dst() * 3600u - 12u * 3600u, hh, mm;
            udiv(t, 86400, &t);
            hh = udiv(t, 3600, &t);
            mm = udiv(t, 60, &t);
            ln_num(9, hh, 2, '0');
            ln[11] = ':';
            ln_num(12, mm, 2, '0');
        } else {
            ln[10] = '#';
            ln_num(11, hl_top + i + 1u, 4, ' ');
        }
        ln_num(16, e.dur > 999u ? 999u : e.dur, 3, ' ');
        ln[19] = 's';
        text(&F_MED, 4, y, ln, e.rssi >= 150u ? C_GREEN : C_TEXT, C_BG);
        n++;
    }
    if (!n)
        text_c(&F_S8, 140, hl_top ? "No older entries" : "Nothing heard yet", C_DIM, C_BG);
}
static void hl_open(void)
{
    in_menu = SCR_LOG;
    hl_top = 0;
    hl_was = (uint8_t)xf_wake();
    if (!hl_known)
        hl_find();
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, "Heard", C_TEXT, C_BG);
    text_c(&F_S8, 284, "Up/Down: older/newer  back", C_DIM, C_BG);
    hl_draw();
}
static void hl_close(void)
{
    if (hl_was)
        hw_release();
    hl_was = 0;
}
static void hl_key(uint32_t k)
{
    if (k == K_DOWN || k == K_UP) {
        if (k == K_DOWN)
            hl_top = (uint16_t)(hl_top + 9u < HL_N ? hl_top + 9u : 0);
        else
            hl_top = (uint16_t)(hl_top >= 9u ? hl_top - 9u : 0);
        hl_draw();
    } else if (k == K_BACK)
        tool_close();
}

/* Morse practice: OK plays five random letters, shown once they have been sent (copy them by ear first);
   # plays the APRS callsign; * changes the speed. Sound from the speaker only, nothing is transmitted. */
static uint8_t cw_wpm;                            /* 0 = 15 wpm */
#define CW_WPM (cw_wpm ? cw_wpm : 15u)
static void cw_char(uint32_t c)                    /* one letter or digit, then the gap after it */
{
    static const uint8_t mc[36] = {                /* bits from the top: 1 = dash; length in the low 3 bits */
        0x42, 0x84, 0xA4, 0x83, 0x01, 0x24, 0xC3, 0x04, 0x02, 0x74, 0xA3, 0x44, 0xC2, 0x82, 0xE3, 0x64,
        0xD4, 0x43, 0x03, 0x81, 0x23, 0x14, 0x63, 0x94, 0xB4, 0xC4,
        0xFD, 0x7D, 0x3D, 0x1D, 0x0D, 0x05, 0x85, 0xC5, 0xE5, 0xF5 };
    uint32_t r, dot = udiv(1200u, CW_WPM, &r), v, n;
    if (c == ' ') {
        boot_note(0, dot * 4u);
        return;
    }
    v = c >= 'A' && c <= 'Z' ? mc[c - 'A'] : c >= '0' && c <= '9' ? mc[26u + c - '0'] : 0;
    n = v & 7u;
    for (uint32_t i = 0; i < n && !tts_dead; i++) {
        boot_note(700, (v & (0x80u >> i)) ? dot * 3u : dot);
        boot_note(0, dot);
    }
    boot_note(0, dot * 2u);
}
static void cw_play(const char *s)
{
    if (is_open)
        squelch(0);
    rf_write(0x30, 0x0000);
    spk_begin(1999u, 1000u);
    tts_dead = 0;
    for (; *s && !tts_dead; s++)
        cw_char((uint8_t)*s);
    R32(GPIOC + BRR) = SPK;
    R32(TIM1_BASE + 0x00) = 0;
    R32(TIM1_BASE + 0x44) = 0;
    R32(GPIOA + 0x00) = R32(GPIOA + 0x00) & ~(3u << 22);
    rf_tune();
}
static void cw_draw(void)
{
    ln_clear(16);
    ln_str(0, "Speed ");
    ln_num(6, CW_WPM, 2, ' ');
    ln_str(9, "wpm");
    lcd_rect(0, 60, WIDTH, 24, C_BG);
    text_c(&F_MED, 60, ln, C_TEXT, C_BG);
}
static void cw_open(void)
{
    in_menu = SCR_CW;
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, "Morse", C_TEXT, C_BG);
    cw_draw();
    text_c(&F_S8, 250, "OK: 5 letters to copy", C_DIM, C_BG);
    text_c(&F_S8, 268, "#: my call   *: speed", C_DIM, C_BG);
    text_c(&F_S8, 286, "back: leave", C_DIM, C_BG);
}
static void cw_key(uint32_t k)
{
    char g[8];
    if (k == K_BACK)
        tl_open();
    else if (k == K_STAR) {
        cw_wpm = (uint8_t)(CW_WPM >= 25u ? 5u : CW_WPM + 5u);
        cw_draw();
    } else if (k == K_OK) {
        uint32_t r;
        lcd_rect(0, 120, WIDTH, 60, C_BG);
        text_c(&F_MED, 130, "listen...", C_DIM, C_BG);
        for (uint32_t i = 0; i < 5u; i++) {
            tick_seed = tick_seed * 1103515245u + 12345u;
            udiv(tick_seed >> 16, 26, &r);
            g[i] = (char)('A' + r);
        }
        g[5] = 0;
        cw_play(g);
        lcd_rect(0, 120, WIDTH, 60, C_BG);
        text_c(&F_MED, 140, g, C_ACCENT, C_BG);
    } else if (k == K_HASH) {
        if (!ap_call) {
            text_c(&F_S8, 190, "Set a callsign in APRS first", C_ORNG, C_BG);
            return;
        }
        ap_unpack(g);
        lcd_rect(0, 120, WIDTH, 60, C_BG);
        text_c(&F_MED, 140, g, C_ACCENT, C_BG);
        cw_play(g);
    }
}

/* Registers: the radio chip's registers, read live (nothing is written). Up/Down: eight at a time. */
static uint8_t rg2_at;
static void rg2_draw(void)
{
    static const char hx[] = "0123456789ABCDEF";
    for (uint32_t i = 0; i < 8u; i++) {
        uint32_t r = rg2_at + i, v = rf_read_up(r);
        ln_clear(12);
        ln[0] = hx[r >> 4]; ln[1] = hx[r & 15u]; ln[2] = ':';
        ln[4] = hx[v >> 12]; ln[5] = hx[(v >> 8) & 15u]; ln[6] = hx[(v >> 4) & 15u]; ln[7] = hx[v & 15u];
        text(&F_MED, 60, 56u + i * 26u, ln, C_TEXT, C_BG);
    }
}
static void rg2_open(void)
{
    in_menu = SCR_REG;
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, "Registers", C_TEXT, C_BG);
    text_c(&F_S8, 284, "Up/Down: page  OK: read  back", C_DIM, C_BG);
    rg2_draw();
}
static void rg2_key(uint32_t k)
{
    if (k == K_BACK)
        tl_open();
    else {
        if (k == K_DOWN) rg2_at = (uint8_t)((rg2_at + 8u) & 0x7Fu);
        if (k == K_UP) rg2_at = (uint8_t)((rg2_at - 8u) & 0x7Fu);
        rg2_draw();
    }
}

/* 8.3 Radio check: the hardware report goes out over the cable once a second, for wavexradio.com/check. */
static void chk_open(void)
{
    in_menu = SCR_CHK;
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, "Radio check", C_TEXT, C_BG);
    text_c(&F_S8, 100, "Plug in the cable, then open", C_TEXT, C_BG);
    text_c(&F_MED, 134, "wavexradio.com/check", C_ACCENT, C_BG);
    text_c(&F_S8, 166, "and click Check my radio.", C_TEXT, C_BG);
    text_c(&F_S8, 284, bt_link ? "Turn Bluetooth off first" : "Sending. Back to stop.", C_DIM, C_BG);
}
static void chk_send(void)
{
    if (bt_link)
        return;
    puts_("#wx fw=" FW_VER " rf=");
    put_hex(rf_read(0), 4);
    puts_(" fm=");
    puts_(fm_dev ? "22" : "60");
    puts_(" flash=");
    put_hex(xf_id(), 6);
    puts_(" batt=");
    bt_dec(batt);
    puts_(" tx=");
    puts_(RX_LOCK ? "locked" : tx_off ? "off" : (wxcfg()->flags & 2u) ? "wide" : "on");
    puts_(" hide=");
    put_hex(wxcfg()->hide, 8);
    puts_(" gps=");
    put(g_fix ? '1' : '0');
    puts_(" end");
    eol();
}

/* ---- 8.5: changing the channel list on the radio ----------------------------------------------------
   The list in the memory chip is changed a 4 KB sector at a time, and a sector can only be wiped whole. So the
   new sector is first built in a spare one (SCR_SEC), a note of where it belongs goes into another (JRN_SEC),
   and only then is the real one wiped and filled from the spare. If the power goes in the middle, the note is
   found at the next start and the copy is done again: a change is made in full or not at all. */
static void xw_copy(uint32_t to)                    /* the spare sector into its place */
{
    xw_erase(to);
    for (uint32_t o = 0; o < 4096u; o += 256u) {
        xf_read(SCR_SEC + o, XPG, 256);
        xw_page(to + o, XPG, 256);
    }
    xw_erase(JRN_SEC);
}
static void xw(uint32_t addr, const uint8_t *d, uint32_t n)   /* n bytes at addr; they may run on into the next sector */
{
    uint32_t woke;
    if (addr < CHX_BASE || addr + n > ZON_BASE)    /* only ever the channel list */
        return;
    woke = xf_wake();
    while (n) {
        uint32_t sec = addr & ~0xFFFu, k = 4096u - (addr & 0xFFFu), j[2];
        if (k > n)
            k = n;
        xw_erase(SCR_SEC);
        for (uint32_t o = 0; o < 4096u; o += 256u) {
            xf_read(sec + o, XPG, 256);
            for (uint32_t i = 0; i < k; i++)
                if (((addr + i) & 0xF00u) == o)
                    XPG[(addr + i) & 0xFFu] = d[i];
            xw_page(SCR_SEC + o, XPG, 256);
        }
        j[0] = 0x4C4E524Au;                        /* "JRNL" */
        j[1] = sec;
        xw_page(JRN_SEC, (uint8_t *)j, 8);
        xw_copy(sec);
        addr += k;
        d += k;
        n -= k;
    }
    if (woke)
        hw_release();
}
/* Change n bytes of channel i, off bytes into its record. A radio still on its built-in list first gets that
   list copied into the chip. Then everything is read afresh. */
static void ch_edit(uint32_t i, uint32_t off, const void *d, uint32_t n)
{
    uint32_t cnt = NCHAN, h[4], woke = xf_wake();
    text_c(&F_MED, 296, "Saving...", C_ORNG, C_BG);
    if (!chx_n) {
        h[0] = 0x42584843u; h[1] = cnt; h[2] = h[3] = 0;
        xw_erase(CHX_BASE);
        for (uint32_t o = 0; o < 16u + cnt * 28u; o += 256u) {
            for (uint32_t b = 0; b < 256u; b++)
                XPG[b] = o + b < 16u ? ((const uint8_t *)h)[o + b] : ((const uint8_t *)chtab()->c)[o + b - 16u];
            xw_page(CHX_BASE + o, XPG, 256);
        }
    }
    xw(CHX_BASE + 16u + i * 28u + off, d, n);
    if (i >= cnt) {
        cnt = i + 1u;
        xw(CHX_BASE + 4u, (const uint8_t *)&cnt, 4);
    }
    if (woke)
        hw_release();
    chx_init();
}

/* The channel menu: hold the lower side key. Find a channel by typing its name on the keys (2 = A, B or C, as on
   a telephone), save the VFO as a new channel, rename, put the channel in a zone, delete it, choose the zone shown. */
static uint8_t cm_i, cm_st, cm_n, cm_tap, cm_sure, cm_z, cm_hits, cm_sel, cm_123;
static uint32_t cm_at;
#define CM_T ((char *)0x20003300u)                  /* the name being typed, or the keys of a search */
#define CM_HIT ((uint16_t *)0x20003310u)            /* up to 6 channels found */
static uint32_t cm_digit(uint32_t c)               /* the key a letter sits on */
{
    static const char at[] = "22233344455566677778889999";
    if (c >= 'a' && c <= 'z')
        c -= 32u;
    return c == ' ' ? '0' : c >= 'A' && c <= 'Z' ? (uint32_t)at[c - 'A'] : c;
}
static void cm_find(void)
{
    uint32_t n = 0, woke = xf_wake();
    for (uint32_t i = 0; cm_n && i < NCHAN && n < 6u; i++) {
        const Chan *c;
        if (!ch_key(i))
            continue;
        c = &CH(i);
        for (uint32_t st = 0; st < 12u && c->name[st]; st++) {
            uint32_t k = 0;
            while (k < cm_n && st + k < 12u && cm_digit((uint8_t)c->name[st + k]) == (uint8_t)CM_T[k])
                k++;
            if (k == cm_n) {
                CM_HIT[n++] = (uint16_t)i;
                break;
            }
        }
    }
    cm_hits = (uint8_t)n;
    cm_sel = 0;
    if (woke)
        hw_release();
}
static void cm_draw(void)
{
    static const char *const nm[5] = { "Find channel", "Rename", "Its zone", "Delete", "Show zone" };
    tool_bar(cm_st == 3u ? "FIND" : cm_st ? "NAME" : "CHANNELS");
    if (!cm_st) {
        for (uint32_t i = 0; i < 5u; i++) {
            uint32_t y = 36u + i * 54u, bg = i == cm_i ? C_BLUE : C_TILE, live = mode == M_CH || !(i == 2u || i == 3u);
            rcard(16, y, 208, 48, bg);
            text(&F_MED, 26, y + 3u, i == 1u && mode != M_CH ? "Save as channel" : i == 3u && cm_sure ? "Sure? OK again" : nm[i], live ? C_TEXT : C_DIM, bg);
            if (i == 4u || (i == 2u && live))
                text(&F_S8, 26, y + 27u, zone_name(i == 2u ? cm_z : zone), C_TEXT, bg);
        }
        return;
    }
    CM_T[cm_n] = 0;
    rcard(16, 44, 208, 40, C_TILE);
    text(&F_MED, 26, 52, CM_T, C_TEXT, C_TILE);
    lcd_rect(26u + cm_n * 11u, 76, 10, 2, C_ACCENT);
    if (cm_st == 3u) {
        uint32_t woke = xf_wake();
        for (uint32_t r = 0; r < cm_hits; r++) {
            const Chan *c = &CH(CM_HIT[r]);
            uint32_t q, bg = r == cm_sel ? C_BLUE : C_BG;
            ln_clear(21);
            ln_str(0, c->name);
            ln_num(12, udiv(c->f, 100000, &q), 3, ' ');
            ln[15] = '.';
            ln_num(16, udiv(q, 10, &q), 4, '0');
            text(&F_MED, 4, 96u + r * 28u, ln, C_TEXT, bg);
        }
        if (woke)
            hw_release();
        hint(6, 268, "Type the name: 2 = A B C ...");
        hint(6, 285, "OK: go there   #: delete");
    } else {
        hint(6, 100, cm_123 ? "Keys type digits." : "2 to 9: letters   0: space");
        hint(6, 117, cm_123 ? "*: letters" : "*: digits   1: . , - /");
        hint(6, 134, "#: delete   OK: save");
    }
    hint(6, 302, "back: channel menu");
}
static void cm_open(void)
{
    if (mode == M_FM)
        return;
    in_menu = SCR_CHM;
    cm_i = cm_st = cm_sure = 0;
    cm_z = (uint8_t)(mode == M_CH ? ch_key(ch) >> 12 : 0);
    cm_draw();
}
static void cm_name(void)                           /* straight to the name of a new channel (after copying a radio) */
{
    cm_open();
    cm_i = cm_st = 1;
    cm_n = 0;
    cm_draw();
}
static void cm_save(void)                           /* the name is typed: a new channel from the VFO, or the new name */
{
    Chan c;
    uint32_t i, r;
    for (i = cm_n; i < 12u; i++)
        CM_T[i] = 0;
    if (mode == M_CH) {
        ch_edit(ch, 14, CM_T, 12);
        return;
    }
    for (i = 0; i < NCHAN && ch_key(i); i++)       /* the first empty place, or one more at the end */
        ;
    if (i >= CHX_MAX)
        return;
    c.f = freq;
    c.shift = vfo_shift();
    c.tone = (uint8_t)tx_tone();
    c.dcs = (uint16_t)cur_dcs();
    if (!c.dcs && !c.tone && ad_code && ad_f == freq)
        c.dcs = (uint16_t)ad_code;
    c.flags = c.dcs ? CH_DCS : 0;
    c.num = (uint16_t)(i < NCHAN ? CH(i).num : i ? CH(i - 1u).num + 1u : 1u);
    c.zone = zone;
    c.mp = 0;
    if (!cm_n) {                                   /* no name typed: the frequency */
        ln_clear(8);
        ln_num(0, udiv(freq, 100000, &r), 3, ' ');
        ln[3] = '.';
        ln_num(4, udiv(r, 10, &r), 4, '0');
        for (r = 0; r < 9u; r++)
            CM_T[r] = ln[r];
    }
    for (r = 0; r < 12u; r++)
        c.name[r] = CM_T[r];
    c.name[11] = 0;
    ch_edit(i, 0, &c, 28);
    mode = M_CH;
    ch = i;
}
static void cm_key(uint32_t k)
{
    uint32_t d = k < 20u ? digit_of[k] : 0xFFu;
    if (!cm_st) {
        if (k == K_BACK) {
            if (mode == M_CH && cm_z != (ch_key(ch) >> 12))
                ch_edit(ch, 26, &cm_z, 1);
        } else if (k == K_UP || k == K_DOWN) {
            do
                cm_i = (uint8_t)(k == K_DOWN ? (cm_i < 4u ? cm_i + 1u : 0) : (cm_i ? cm_i - 1u : 4u));
            while (mode != M_CH && (cm_i == 2u || cm_i == 3u));
            cm_sure = 0;
            cm_draw();
            return;
        } else if (k == K_OK || k == K_P1 || k == K_P2) {
            if (cm_i == 0u) {
                cm_st = 3;
                cm_n = cm_hits = 0;
            } else if (cm_i == 1u) {
                cm_st = 1;
                cm_n = 0;
                if (mode == M_CH)
                    for (const char *q = CH(ch).name; cm_n < 11u && q[cm_n]; cm_n++)
                        CM_T[cm_n] = q[cm_n];
                cm_tap = 0xFF;
            } else if (cm_i == 2u)
                cm_z = (uint8_t)(k == K_P1 ? (cm_z ? cm_z - 1u : 15u) : (cm_z < 15u ? cm_z + 1u : 0));
            else if (cm_i == 4u)
                zone_set(k != K_P1);
            else if (!cm_sure)
                cm_sure = 1;
            else {
                uint32_t live = 0, z = 0;
                for (uint32_t i = 0; i < NCHAN; i++)
                    live += ch_key(i) != 0;
                if (live > 1u)                     /* the last channel stays */
                    ch_edit(ch, 0, &z, 4);
                k = K_BACK;
            }
            if (k != K_BACK) {
                cm_draw();
                return;
            }
        } else
            return;
    } else if (k == K_BACK) {
        cm_st = 0;
        cm_draw();
        return;
    } else if (k == K_HASH) {
        if (cm_n)
            cm_n--;
        cm_tap = 0xFF;
        if (cm_st == 3u)
            cm_find();
        cm_draw();
        return;
    } else if (cm_st == 3u) {
        if (d != 0xFFu && cm_n < 11u) {
            CM_T[cm_n++] = (char)('0' + d);
            cm_find();
        } else if ((k == K_UP || k == K_DOWN) && cm_hits)
            cm_sel = (uint8_t)(k == K_DOWN ? (cm_sel + 1u < cm_hits ? cm_sel + 1u : 0) : (cm_sel ? cm_sel - 1u : cm_hits - 1u));
        else if (k == K_OK && cm_hits) {
            ch = CM_HIT[cm_sel];
            mode = M_CH;
            if (ch_hide(ch))
                zone = 0;                          /* found outside the zone shown: show them all */
            k = K_BACK;
        }
        if (k != K_BACK) {
            cm_draw();
            return;
        }
    } else if (k == K_OK) {
        cm_save();
    } else if (k == K_STAR) {                      /* letters or digits */
        cm_123 ^= 1u;
        cm_tap = 0xFF;
        cm_draw();
        return;
    } else if (d != 0xFFu) {                       /* a letter key: again within a second and a half = its next letter */
        if (cm_123) {
            if (cm_n < 11u)
                CM_T[cm_n++] = (char)('0' + d);
        } else if (d == cm_tap && cm_n && ck_t - cm_at < 3000u) {
            const char *m = t_taps[d];
            uint32_t j = 0;
            while (m[j] && m[j] != CM_T[cm_n - 1u])
                j++;
            CM_T[cm_n - 1u] = m[j] && m[j + 1u] ? m[j + 1u] : m[0];
        } else if (cm_n < 11u)
            CM_T[cm_n++] = t_taps[d][0];
        cm_tap = (uint8_t)d;
        cm_at = ck_t;
        cm_draw();
        return;
    } else
        return;
    if (ch_hide(ch))                               /* deleted, or moved out of the zone shown */
        bump(1);
    in_menu = SCR_HOME;
    retune();
    home_draw();
}

/* The TOOLS app: a list. *//* The TOOLS app: a list. */
#define TL_N 6u
static void tl_draw(void)
{
    static const char *const nm[TL_N] = { "Heard log", "Morse", "Antenna test", "Registers", "Radio check", "Website link" };
    for (uint32_t i = 0; i < TL_N; i++) {
        uint32_t y = 56u + i * 44u, bg = i == tl_i ? C_BLUE : C_TILE;
        rcard(16, y, 208, 38, bg);
        text(&F_MED, 30, y + 8u, nm[i], C_TEXT, bg);
    }
}
static void tl_open(void)
{
    in_menu = SCR_TOOLS;
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, "Tools", C_TEXT, C_BG);
    tl_draw();
}
static void tl_key(uint32_t k)
{
    if (k == K_BACK)
        tool_close();
    else if (k == K_UP || k == K_DOWN) {
        tl_i = (uint8_t)(k == K_DOWN ? (tl_i + 1u < TL_N ? tl_i + 1u : 0) : (tl_i ? tl_i - 1u : TL_N - 1u));
        tl_draw();
    } else if (k == K_OK) {
        if (tl_i == 0) hl_open();
        else if (tl_i == 1) cw_open();
        else if (tl_i == 2) sm_open();
        else if (tl_i == 3) rg2_open();
        else if (tl_i == 4) chk_open();
        else {
            lk_run(0);
            tl_open();
        }
    }
}

static void on_key(uint32_t k)
{
    if (ck_ring) {                                 /* any key: the timer alarm stops */
        ck_ring = 0;
        return;
    }
    if (wx_alarm) {                                /* any key: the alert has been seen */
        wx_dismiss();
        return;
    }
    if (t_armed && in_menu == SCR_HOME)            /* a key on home: normal radio set-up back first */
        t_close();
    if (nb_left) {                                 /* a message banner up: OK opens Messages, any key closes it */
        nb_left = 0;
        if (in_menu == SCR_HOME) {
            if (k == K_OK)
                t_open();
            else
                home_draw();
            return;
        }
    }
    if (in_menu == SCR_APPS) {
        apps_key(k);
        return;
    }
    if (in_menu == SCR_GPS) {
        if (k == K_BACK)
            tool_close();
        else if (k == K_OK)
            gps_show(!gps_view);
        else if (k == K_P1) {
            trip = 0;
            gps_new = 1;
        }
        return;
    }
    if (in_menu >= SCR_RANGE) {
        if (in_menu == SCR_RANGE) rg_key(k);
        else if (in_menu == SCR_WPT) wp_key(k);
        else if (in_menu == SCR_SNAKE) sn_key(k);
        else if (in_menu == SCR_PAC) pm_key(k);
        else if (in_menu == SCR_FLAP) fl_key(k);
#if !WX_PAGER
        else if (in_menu == SCR_TET) tr_key(k);
#endif
        else if (in_menu == SCR_DTMF) dt_key(k);
        else if (in_menu == SCR_SAT) st_key(k);
        else if (in_menu == SCR_APRS) ap_key(k);
        else if (in_menu == SCR_TEXT) t_key(k);
        else if (in_menu == SCR_SMTR) tool_key(k, K_BACK, K_OK, K_UP, K_DOWN, K_P1, K_P2);
        else if (in_menu == SCR_OFFS) of_key(k);
        else if (in_menu == SCR_RPT) rp_key(k);
        else if (in_menu == SCR_CLK) ck_key(k);
        else if (in_menu == SCR_TOOLS) tl_key(k);
        else if (in_menu == SCR_CHM) cm_key(k);
        else if (in_menu == SCR_FC && k == K_OK && fc_same >= 2u && fc_last >= 1800000u && fc_last <= 60000000u) {
            uint32_t r;                            /* 8.5: copy that radio: to the nearest 1.25 kHz, into the VFO; */
            tool_close();                          /* its tone shows up by itself, then the name is asked for */
            freq = udiv(fc_last + 62u, 125, &r) * 125u;
            set_mode(M_VFO);
            note("Keep it keyed");
            cp_due = ck_t + 5000u;
        }
        else if (in_menu == SCR_LOG) hl_key(k);
        else if (in_menu == SCR_CW) cw_key(k);
        else if (in_menu == SCR_REG) rg2_key(k);
        else if (k == K_BACK) tool_close();       /* any screen without keys of its own: back still leaves */
        return;
    }
    if (in_menu > SCR_MENU) {
        tool_key(k, K_BACK, K_OK, K_UP, K_DOWN, K_P1, K_P2);
        return;
    }
    if (in_menu) {
        if (bt_sub > 1u) {
            tn_sub_key(k);
            return;
        }
        if (bt_sub) {
            bt_sub_key(k);
            return;
        }
        if (k == K_UP || k == K_DOWN) {
            menu_move(k == K_DOWN);
            tt_v = tt_n = 0;
        } else if (menu_i == MI_MDC && digit_of[k] != 0xFFu) {
            mdc_new = ((mdc_id() << 4) | digit_of[k]) & 0xFFFFu;
            mdc_dirty = 1;
            menu_row(menu_i);
        } else if (k == K_OK || k == K_P2)
            menu_change(1);
        else if (k == K_P1)
            menu_change(0);
        else if (k == K_BACK) {
            if (mdc_dirty) {                       /* the typed MDC ID into flash, once */
                mdc_dirty = 0;
                of_put(MDC_WORD, mdc_new);
            }
            set_flush();                           /* 8.5: and the settings, right away */
            home_draw();
        }
        return;
    }
    if (k == K_OK) {
        apps_open();
        return;
    }
    if (scanning && mode == M_CH && k == K_BACK) {    /* Back during a scan: leave this channel out from now on */
        sk_put(ch, 1);
        scan_hold = scan_wait = 0;
        move(1);
        note("Skipped");
        return;
    }
    if (scanning && (k == K_UP || k == K_DOWN)) {  /* Up or Down during a scan: move on now, the scan goes on */
        scan_hold = scan_wait = 0;
        move(k == K_UP);
        return;
    }
    if (scanning && k != K_HASH) {                /* any other key stops a scan */
        scanning = 0;
        draw_status();
    }
    if (k < 20u && digit_of[k] != 0xFFu) {
        uint32_t want;
        entry = entry * 10u + digit_of[k];
        nentry++;
        if (nentry == 1)
            ent_lead = digit_of[k];
        want = mode == M_FM ? (ent_lead >= 8u ? 3u : 4u) : mode == M_CH ? 3u : 6u;   /* FM (8.5): 9 2 5 is 92.5, 1 0 1 5 is 101.5
                                                                                   (a leading 0 still works); channels: 3 digits */
        if (nentry == 1)
            draw_name();
        if (nentry == want) {
            uint32_t e = entry;
            entry = nentry = 0;
            if (mode == M_FM) {
                if (e >= 875u && e <= 1080u)
                    fm = e;
            } else if (mode == M_CH) {
                for (uint32_t i = 0; i < NCHAN; i++)
                    if (CH(i).num == e)
                        ch = i;
                draw_status();
            } else if (wide_rx ? (e >= 14000u && (e < 660000u || (e >= 894000u && e < 1850000u))) : (e >= 100000u && e < 600000u)) {
                uint32_t c = chan_at(e * 100u);
                freq = e * 100u;
                if (c) {                          /* a saved channel there (462.562 finds 462.5625): go to it */
                    ch = c - 1u;
                    mode = M_CH;
                    draw_status();
                }
            }
            retune();
        } else
            draw_freq();
    } else if (k == K_BACK) {
        uint32_t stepped = !nentry && mode == M_VFO;
        if (stepped)                              /* nothing being typed: the back key changes the tuning step */
            step_i = step_i + 1u < NSTEPS ? step_i + 1 : 0;
        entry = nentry = 0;
        draw_freq();
        draw_name();
        if (stepped) {                            /* and says so for a moment */
            ln_clear(21);
            ln_str(0, "Step ");
            ln_str(5, step_name[step_i]);
            name_put(C_ORNG);
            sq_note = 90;
        }
    } else if ((k == K_SIDE0 || k == K_SIDE1) && stu_key[k - K_SIDE0]) {   /* 8.5: Studio gave this key another job */
        side_act(stu_key[k - K_SIDE0]);
    } else if (k == K_SIDE0) {                    /* lower side button: channels <-> VFO */
        scanning = 0;
        set_mode(mode == M_FM ? before_fm : mode == M_CH ? M_VFO : M_CH);
        before_fm = mode;
    } else if (k == K_SIDE1) {                    /* top side button: FM broadcast on and off */
        if (mode == M_FM)
            set_mode(before_fm);
        else {
            before_fm = mode;
            set_mode(M_FM);
        }
    } else if (k == K_UP || k == K_DOWN)
        move(k == K_UP);
    else if (k == K_OK)
        ;                                          /* handled above: opens the menu */
    else if (k == K_STAR)                         /* * : the other side, A or B (from FM broadcast too) */
        ab_switch();
    else if (mode == M_FM)
        ;                                          /* the remaining keys do nothing for FM broadcast */
    else if (k == K_HASH) {                       /* # : scan on and off */
        scanning ^= 1u;
        scan_hold = scan_wait = 0;
        draw_status();
    }
    else if (k == K_P1 || k == K_P2) {
        if (k == K_P2 && sql < 9u) sql++;
        if (k == K_P1 && sql > 0u) sql--;
        if (sq_fac)
            sq_set(rxf());
        mon = 0;
        draw_status();
        ln_clear(21);                              /* say it plainly for a moment where the name is */
        ln_str(0, "Squelch  ");
        ln[9] = (char)('0' + sql);
        ln_str(11, sql ? "of 9" : "open");
        name_put(C_ORNG);
        sq_note = 90;
    }
}

/* Signal strength, squelch and scanning: called every 20 ms outside FM broadcast. */
static uint32_t other_freq(void)
{
    return other.mode == M_CH ? CH(other.ch).f : other.freq;
}

/* FM watch: while FM broadcast plays, the radio chip listens on the side shown below the FM card (its
   frequency only, no tone check). When somebody talks there the music is muted (the FM chip stays tuned)
   and their voice plays; about 2.5 s after they stop, the music comes back. Settings > FM watch. */
static uint32_t other_freq(void);
static void fm_watch_arm(void)
{
    fmw_open = fmw_hi = fmw_lo = fmw_hold = 0;
    if (fmw_off)
        return;
    rf_tune();                                     /* receive set-up, then the other side's frequency */
    rf_hop(other_freq());
    if (sq_fac)
        sq_set(other_freq());
    rf_audio(0);
}
static void fm_watch(void)
{
    uint32_t th = SQ_TH;
    if (fmw_off)
        return;
    rssi = rf_read(0x67) & 0x1FFu;
    if (sq_fac) {                                  /* the chip's decision */
        uint32_t sg = sq_seen(rssi);
        fmw_hi = sg ? fmw_hi + 1u : 0;
        fmw_lo = sg ? 0 : fmw_lo + 1u;
    } else {
        fmw_hi = rssi >= th ? fmw_hi + 1u : 0;
        fmw_lo = rssi + 8u < th ? fmw_lo + 1u : 0;
    }
    if (!fmw_open) {
        if (fmw_hi >= 3u) {                        /* somebody talks: music muted, their voice on */
            fmw_open = 1;
            fmw_hold = 100;
            fm_write(0x02, FM_REG2 & ~0x4000u);
            R32(GPIOA + BSRR) = FM_SEL;
            squelch(1);
            bl_wake();
            draw_name();
            draw_meter(1);
        }
        return;
    }
    if (!fmw_lo)
        fmw_hold = 100;                            /* still there: about 2.5 s more after it ends */
    else if (!--fmw_hold) {                        /* gone: back to the music */
        fmw_open = 0;
        squelch(0);
        R32(GPIOA + BRR) = FM_SEL;
        fm_tune();                                 /* the station again (re-tuned, in case the switch upset it) */
        draw_name();
        draw_meter(1);
        return;
    }
    draw_meter(0);
}

static void listen(void)
{
    uint32_t th = SQ_TH, want;
    if (dw_phase) {                                /* dual watch: a short look at the other side */
        uint32_t r = rf_read(0x67) & 0x1FFu;
        dw_hit = sq_seen(r) ? dw_hit + 1 : 0;
        if (dw_hit >= 2u) {                        /* a signal there: that side becomes the one in use */
            ab_switch();
            dw_hold = 150;
        } else if (++dw_cnt >= (sq_fac ? 6u : 4u)) {       /* the chip's decision takes a little longer to come */
            dw_phase = 0;
            rf_hop(rxf());
            if (sq_fac)
                sq_set(rxf());
            hi = lo = 0;
        }
        return;
    }
    uint32_t need = (rx_tone() || rx_dcs()) && !mon, found, opn = 2;
    if (sq_fac) {                                  /* Factory: the chip's decision, nothing else */
        uint32_t f0c = rf_read(0x0C), sg = (f0c >> 1) & 1u;
        found = !need || (f0c & 0x0400u);
        rssi = rf_read(0x67) & 0x1FFu;
        hi = sg && found ? hi + 1 : 0;
        lo = sg ? 0 : lo + 1;
        opn = scanning ? 2u : 3u;
    } else {                                       /* Classic: the reading against 78 + 12 x level, as up to 7.2 */
        found = !need || (rf_read(0x0C) & 0x0400u);
        rssi = rf_read(0x67) & 0x1FFu;
        hi = rssi >= th && found ? hi + 1 : 0;
        lo = rssi + 8u < th ? lo + 1 : 0;
    }
    tone_lost = found ? 0 : tone_lost + 1u;
    want = is_open;
    if (mon || (sql == 0 && !need))
        want = 1;
    else if (need && is_open && tone_lost >= 15u)  /* carrier still there but the tone has gone */
        want = 0;
    else if (hi >= opn)
        want = 1;
    else if (is_open && lo >= 3u && hl_pk >= rssi + 50u)   /* 8.5: a strong carrier that drops 25 dB at once has
                                                              ended: shut now, not after the hang, so the noise
                                                              burst (squelch tail) is not heard */
        want = 0;
    else if (lo >= (scanning ? 6u : 15u) || (scanning && !is_open))   /* 8.3: about 0.3 s of hang, so a fluttering signal stays open */
        want = hi >= opn;
    if (text_hush) {
        text_hush--;
        want = 0;
    }
    if (is_open && rssi > hl_pk)
        hl_pk = (uint16_t)rssi;
    if (want != is_open) {
        hl_heard(want);
        if (want && sql && !mon) {                 /* remember where and when something was heard */
            if (act[0].f != freq || up_s - act[0].t > 30u)
                for (uint32_t i = 7; i > 0; i--) {
                    act[i].f = act[i - 1].f;
                    act[i].t = act[i - 1].t;
                    act[i].level = act[i - 1].level;
                }
            act[0].f = freq;
            act[0].t = up_s;
            act[0].level = (uint16_t)rssi;
        }
        squelch(want);
        draw_rx();
    }
    draw_meter(0);
    if (is_open && !mon && !at_off && ++at_tick >= 8u) {      /* auto tone: what the repeater sends */
        uint32_t r, v = rf_read(0x68), best = 0, bd = 11;
        at_tick = 0;
        if (!(v & 0x8000u)) {
            uint32_t t10 = udiv((v & 0x1FFFu) * 4843u, 10000, &r);
            for (uint32_t i = 0; i < 50u; i++) {
                uint32_t d = tone_regs[i][0] > t10 ? tone_regs[i][0] - t10 : t10 - tone_regs[i][0];
                if (d < bd) {
                    bd = d;
                    best = i + 1u;
                }
            }
        }
        if (!best && !rx_tone() && !rx_dcs()) {    /* no tone: perhaps a DCS code (bit 15 of 0x69 clear = found) */
            uint32_t hi = rf_read(0x69), code = 0;
            if (!(hi & 0x8000u)) {
                uint32_t lo = rf_read(0x6A) & 0xFFFu;
                for (uint32_t pass = 0; pass < 2u && !code; pass++, lo ^= 0xFFFu)
                    if ((lo >> 9) == 4u)
                        for (uint32_t i = 0; i < NDCS; i++)
                            if (dcs_codes[i] == (lo & 0x1FFu))
                                code = lo & 0x1FFu;
            }
            ad_hits = code && code == ad_last ? ad_hits + 1u : 0;
            ad_last = code;
            if (ad_hits == 3u && (ad_code != code || ad_f != freq)) {
                ad_code = code;
                ad_f = freq;
                draw_info();
            }
        }
        at_hits = best && best == at_last ? at_hits + 1u : 0;
        at_last = best;
        if (at_hits == 3u && (at_tone != best || at_f != freq)) {
            at_tone = best;
            at_f = freq;
            draw_info();
        }
    }
    if (dual && !scanning && !mon && sql && in_menu != SCR_HUNT) {
        if (is_open)
            dw_hold = 150;                         /* stay three seconds after a signal ends */
        else if (dw_hold)
            dw_hold--;
        else if (++dw_cnt >= 15u) {                /* every 300 ms of quiet */
            dw_cnt = 0;
            dw_hit = 0;
            dw_phase = 1;
            rf_hop(other_freq());
            if (sq_fac)
                sq_set(other_freq());
        }
    }
    if (!scanning) {
        scan_back = 0;
        return;
    }
    if (is_open && !mon && sql)
        scan_hold = 150;                           /* stay three seconds after the signal drops */
    else if (scan_hold)
        scan_hold--;
    else if (scan_wait)
        scan_wait--;
    else {
        if (scan_back) {                           /* back from the look at the priority channel */
            ch = scan_back - 1u;
            scan_back = 0;
            move(1);
        } else if (prio && mode == M_CH && prio <= NCHAN && ch != prio - 1u && (++scan_n & 3u) == 0) {
            scan_back = ch + 1u;
            ch = prio - 1u;
            retune();
            draw_status();
        } else
            move(1);
        scan_wait = sq_fac ? 4 : 3;                /* the chip's decision takes a little longer to come */
    }
}


/* ---- boot logo and jingle ("WAVEX") -----------------------------------------------------------------
   An antenna sending three waves (green, blue, cyan) in step with a rising C-major arpeggio. The sound
   goes out the same way as speech: timer 1 on PA11, 8000 samples a second. */
#include "logo.h"
static void half_disc(uint32_t cx, uint32_t cy, uint32_t r, uint32_t color, uint32_t full)
{
    for (uint32_t dy = 0; dy <= r; dy++) {
        uint32_t dx = isqrt(r * r - dy * dy);
        lcd_rect(cx - dx, cy - dy, 2u * dx + 1u, 1, color);
        if (full && dy)
            lcd_rect(cx - dx, cy + dy, 2u * dx + 1u, 1, color);
    }
}

static void boot_wave(uint32_t r, uint32_t color)  /* a ring: a coloured half disc with the inside cleared */
{
    half_disc(120, 126, r, color, 0);
    half_disc(120, 126, r - 6u, C_BG, 0);
    half_disc(120, 126, 8, C_YEL, 1);
}

static void boot_note(uint32_t hz, uint32_t ms)
{
    uint32_t phase = 0, step = hz * 2097u, n = ms * 8u;     /* 2^24 / 8000 = 2097: phase in 1/2^24 turns */
    for (uint32_t i = 0; i < n && !tts_dead; i++) {
        int32_t env = i < 220u ? (int32_t)i : n - i < 400u ? (int32_t)(((n - i) * 36044u) >> 16) : 220;
        int32_t v = hz ? (tts_sin[(phase >> 16) & 255u] * env) >> 8 : 0;
        phase += step;
        tts_out(v);
    }
}

static void boot_show(void)
{
    uint32_t y0 = 268;
    lcd_clear();
    if (stu_fl & 2u) {                             /* 8.5: Studio's picture, a row at a time from the memory chip */
        uint8_t *b = (uint8_t *)0x20003400u;
        uint32_t woke = xf_wake();
        R32(GPIOA + BSRR) = LCD_BL;
        for (uint32_t y = 0; y < HEIGHT; y++) {
            xf_read(PIC_BASE + y * 480u, b, 480);
            lcd_window(0, y, WIDTH, 1);
            for (uint32_t i = 0; i < 480u; i++)
                wr_byte(b[i]);
            R32(GPIOC + BSRR) = LCD_CS;
        }
        if (woke)
            hw_release();
        y0 = 276;
    } else {
    half_disc(120, 126, 8, C_YEL, 1);                                /* the antenna */
    lcd_rect(117, 134, 6, 43, C_CYAN);
    lcd_rect(105, 177, 30, 5, C_CYAN);
    lcd_rect(96, 187, 48, 3, C_BLUE);
    for (uint32_t y = 0; y < 52; y++) {                                /* the name */
        uint32_t start = 0, on = 0;
        for (uint32_t x = 0; x <= 140; x++) {
            uint32_t bit = x < 140u && ((logo_word[y][x >> 3] >> (7u - (x & 7u))) & 1u);
            if (bit && !on) { start = x; on = 1; }
            if (!bit && on) { lcd_rect(50 + start, 205 + y, x - start, 1, C_TEXT); on = 0; }
        }
    }
    if (!(stu_fl & 4u))
        text(&F_MED, 60, 268, "UV-32 RADIO", C_DIM, C_BG);
    lcd_rect(82, 312, 76, 3, C_CYAN);
    }
    if (stu_fl & 4u) {                             /* the call sign, and under it Studio's second line */
        char *t = xr(STU_BASE + 0x34u, 36, 0);
        uint32_t two;
        t[36] = t[11] = 0;
        two = t[12] != 0;
        if (y0 == 276u) {                          /* 8.5: over a picture: one even band along the bottom edge,
                                                      not a box around each line */
            uint32_t top = two ? 320u - 22u - 17u - 3u : 320u - 22u - 3u;
            lcd_rect(0, top, 240, 320u - top, C_BG);
            y0 = top + 2u;
        }
        text_c(&F_MED, y0, t, C_TEXT, C_BG);
        if (two)
            text_c(&F_SML, y0 + 22u, t + 12, C_DIM, C_BG);
    }
    R32(GPIOA + BSRR) = LCD_BL;
}

/* After the radio chip is set up (the speaker path only works then, as speech found): jingle and waves. */
static void boot_play(void)
{
    static const uint16_t notes[7][2] = { { 523, 160 }, { 0, 40 }, { 659, 170 }, { 0, 40 }, { 784, 190 }, { 0, 40 }, { 1047, 480 } };
    rf_write(0x30, 0x0000);
    /* sound: timer 1 as speech sets it up */
    for (uint32_t tries = 0; tries < 2; tries++) {   /* the same start as speech; again if the timer did not run */
        spk_begin(1999u, 1000u);
        tts_dead = 0;
        boot_note(0, 30);
        if (!tts_dead)
            break;
        delay_ms(50);
    }
    if (stu_nj || (stu_fl & 2u))                   /* 8.5: an own jingle or picture: no waves over it */
        stu_play(notes[0], 7, 0x58, stu_nj);
    else
    for (uint32_t i = 0; i < 7; i++) {
        boot_note(notes[i][0], notes[i][1]);
        if (i == 1) boot_wave(34, C_GREEN);                          /* the waves go out with the notes */
        if (i == 3) boot_wave(52, C_BLUE);
        if (i == 5) boot_wave(70, C_CYAN);
        if (i == 5) { boot_wave(52, C_BLUE); boot_wave(34, C_GREEN); }
    }
    R32(GPIOC + BRR) = SPK;
    R32(TIM1_BASE + 0x00) = 0;
    R32(TIM1_BASE + 0x44) = 0;
    R32(GPIOA + 0x00) = R32(GPIOA + 0x00) & ~(3u << 22);
    delay_ms(300);
    rf_tune();
}

void main_c(void)
{
    uint32_t last = K_NONE, stable = 0, tick = 0, r30, hold_key = K_NONE;   /* K_NONE: no key is being timed (Back is key 0) */

    SYST_CSR = 0;
    SYST_RVR = 96000u - 1u;
    SYST_CVR = 0;
    SYST_CSR = 5;
    pins_init();
    ck_init();
    make_input_pullup(GPIOC, 8);
    make_input_pullup(GPIOC, 9);
    R32(GPIOA + BSRR) = FM_SEL;
    make_output(GPIOA, 13);
    R32(GPIOF + BSRR) = FM_SDA | FM_SCL;
    make_output(GPIOF, 4);
    make_output(GPIOF, 5);
#ifdef WX_PAGER_PREVIEW
    say("uv32 fw " FW_VER " POCSAG preview");
#else
    say("uv32 fw " FW_VER);
#endif
    lcd_init();
    lcd_clear();
    sql = 3;
    step_i = 2;
    fm = 949;
    mode = M_CH;
    chx_init();                                   /* 8.4: a channel list in the memory chip, if one was loaded */
    for (ch = 0; ch + 1 < NCHAN && CH(ch).f != 16255000u; ch++)     /* start on the weather channel if the list has it */
        ;
    if (CH(ch).f != 16255000u)                      /* 8.5: or on the first channel */
        ch = 0;
    freq = CH(ch).f;
    other.mode = M_VFO;                           /* side B starts as a VFO on 146.520 */
    other.freq = 14652000u;
    tz12 = 12;                                    /* UTC until set otherwise (Settings > Zone) */
    saver_off = 1;                                 /* battery saver: off unless switched on in Settings */
    fmw_off = 1u;                                 /* 8.5: FM watch Off unless saved On */
    set_load();                                   /* then whatever was saved last time */
    if (ch_hide(ch))
        bump(1);
    pal_load();
    lcd_clear();
    boot_show();                                  /* stays up until the home screen is drawn */
    if (mode == M_VFO)
        rp_match();
    wp_load();
    batt_init();
    batt_read();
    {                                              /* 8.4c: Settings > Chip, from the offsets page */
        volatile const uint16_t *pg = (volatile const uint16_t *)OF_PAGE;
        if (pg[511] == OF_MAGIC && pg[CHIP_WORD] == 1u)
            chip_set = 1;
        if (pg[511] == OF_MAGIC && pg[MIC_WORD] >= 1u && pg[MIC_WORD] <= 5u)
            mic_lv = (uint8_t)pg[MIC_WORD];
        if (pg[511] == OF_MAGIC && pg[SND_WORD] == 1u)
            snd_wx = 1u;
        {                                          /* 8.5: a newly flashed build starts with TX on, whatever an
                                                      older build saved; Settings > TX Off still holds from here on */
            extern const uint32_t __ota_end[];         /* the stamp: a checksum of the program as flashed,
                                                          so any new image (and only a new one) counts */
            uint32_t st = 0;
            for (const uint32_t *w = (const uint32_t *)0x08001000u; w < __ota_end; w++)
                st = st * 31u + *w;
            st = (st ^ (st >> 15)) & 0x7FFFu;
            if (pg[511] != OF_MAGIC || pg[FL_WORD] != st) {
                if (!RX_LOCK)
                    tx_off = 0;                    /* saved again within two seconds by set_tick() */
                of_put(FL_WORD, st);
            }
        }
    }
    rf_start();
    rf_tune();
    r30 = rf_read(0x30);
    boot_play();
    /* The memory chip is left alone: no voice from it, no backup, no loading. */
    puts_("#chip r30=");
    put_hex(r30, 4);
    eol();
    R32(0x20001004u) = (uint32_t)u1_drain_isr;   /* the loader's cable-port interrupt: not ours, off */
    R32(0x40013800u) &= ~0x20u;
    NVIC_ICER = 1u << 27;
    NVIC_ICPR = 1u << 27;
    cable_brr = R32(0x4001380Cu);                  /* the loader's cable speed (115200); the GPS speed comes from it */
    if (cable_brr < 100u || cable_brr > 5000u)
        cable_brr = 833u;
    if (gps_keep)
        gps_start();
    bt_pins(0);                                    /* Bluetooth wires idle the factory way before the module wakes */
    bt_power();
    home_draw();
    knob = (R16(GPIOC + IDR) >> 8) & 3u;

    for (;;) {
        uint32_t k;
        delay_ms(2);
        tick++;
#if WX_PAGER
        if (pager_active) {
            pager_poll(tick);
            continue;  /* Pager owns the receiver until Back restores the normal radio. */
        }
#endif
        ck_poll();
        dmr_step();
        if ((tick & 63u) == 0 && in_menu == SCR_CLK)
            ck_draw();

        knob_poll();
        if (cp_due && (int32_t)(ck_t - cp_due) >= 0) {   /* 8.5: a copied radio: its tone has had time to show */
            cp_due = 0;
            if (in_menu == SCR_HOME && mode == M_VFO)
                cm_name();
        }
        if (lk_ff >= 24u) {                        /* 8.5: wavexradio.com is knocking on the cable */
            lk_ff = 0;
            if (in_menu == SCR_HOME && !txing && !bt_link) {
                lk_run(2);
                home_draw();
            }
        }
        tick_seed += 1u + (R16(GPIOC + IDR) & 1u);
        if (knob_turned && bl_dark) {             /* in the dark the knob only brings the light back */
            bl_wake();
            knob_turned = 0;
        }
        if (knob_turned && klock) {              /* keys locked: the knob too */
            knob_turned = 0;
            if (in_menu == SCR_HOME && !txing && !ptt)
                note("Locked: hold *");
        }
        if (knob_turned && !txing && !ptt) {
            int32_t n = knob_turned;
            ps_kick();
            bl_idle = 0;
            knob_turned = 0;
            if (in_menu == SCR_GPS || in_menu == SCR_RANGE || in_menu == SCR_TEXT || (in_menu == SCR_SAT && st_track))
                ;
            else if (in_menu == SCR_APPS)
                on_key(n > 0 ? K_P2 : K_P1);
            else if (in_menu > SCR_MENU)
                on_key(n > 0 ? K_UP : K_DOWN);
            else if (in_menu) {
                for (; n > 0; n--)
                    menu_move(1);
                for (; n < 0; n++)
                    menu_move(0);
            } else {
                scanning = 0;
                for (; n > 1; n--)
                    bump(1);
                for (; n < -1; n++)
                    bump(0);
                move(n > 0);
            }
        }

        if (in_menu == SCR_CHK && (tick & 511u) == 3u)   /* 8.3: the radio check, about once a second */
            chk_send();
        if ((tick & 7u) == 0) {                   /* keys every 16 ms */
            /* The talk button shares its pin with the cable's data line, so it must read low for
               three looks in a row (48 ms) before it counts. */
            uint32_t p;
            ptt_low = (R16(GPIOA + IDR) & (1u << 10)) ? 0 : ptt_low + 1;
            p = ptt_low >= 3u && !tx_off;            /* 8.2 TX off: the talk line is not even looked at (earbud adapters short it) */
            if (ptt_low == 3u && tx_off)             /* 8.4c: but say why nothing happens, once a press */
                note(RX_LOCK ? "TX locked: this build" : "TX off: Settings > TX");
            if (p != ptt) {
                ptt = p;
                bl_wake();
                ps_kick();
                if (wx_alarm && p) {                /* this press only ends the weather alarm: nothing goes out */
                    wx_dismiss();
                    wx_ptt = 1;
                }
                if (p && in_menu && in_menu != SCR_SAT)
                    tool_close();
                if (p && busy_lock && is_open && !mon && !txing) {      /* 8.0: someone is talking: wait */
                    note("Busy");
                    wx_ptt = 1;
                }
                if (p && !wx_ptt && (in_menu != SCR_SAT || st_txf) && tx_ok()) {     /* the satellite screen: only on a pass with an uplink */
                    tx_spent = 0;
                    id_due = 0;                    /* 8.5: the ID reminder (Studio sets the minutes) */
                    if (!id_last || up_s - id_last >= stu_id * 120u)
                        id_t0 = up_s;              /* quiet for two periods: a new conversation starts the count */
                    else if (stu_id && up_s - id_t0 >= stu_id * 60u) {
                        id_t0 = up_s;
                        id_due = 1;
                    }
                    id_last = up_s;
                    tx_start();
                } else if (!p) {
                    wx_ptt = 0;
                    if (txing) {
                        if (roger)
                            roger_out();
                        tail_out();
                        tx_stop();
                    }
                    tx_spent = 0;
                }
                draw_name();
                draw_rx();
            }
            if (vox_lv && !ptt && in_menu == SCR_HOME) {   /* 8.0 VOX */
                if (!txing && vox_hit) {
                    vox_hit = 0;
                    if (!(busy_lock && is_open) && tx_ok() && !tx_spent) {
                        tx_start();
                        rf_write(0x3F, 0x0010);    /* tell when the voice stops */
                        rf_write(0x02, 0);
                        vox_tx = 1;
                        draw_name();
                        draw_rx();
                    }
                } else if (txing && vox_tx && (rf_read(0x0C) & 1u)) {
                    uint32_t f2;
                    rf_write(0x02, 0);
                    f2 = rf_read(0x02);
                    if (f2 & 0x0010u) {
                        tail_out();
                        tx_stop();
                        vox_tx = 0;
                        t_armed = 0;
                        draw_name();
                        draw_rx();
                    }
                }
            } else
                vox_hit = 0;
            if (txing && (tx_scans & 63u) == 0)        /* the time left, about once a second */
                draw_name();
            if (txing && ++tx_scans >= TX_LIMIT) {
                tx_stop();
                tx_spent = 1;
                draw_name();
                draw_rx();
            }
            if (sq_note && !--sq_note)            /* the squelch message goes, the name comes back */
                draw_name();
            if (txing || ptt) {                   /* nothing else happens while the button is held */
                knob_turned = 0;
                continue;
            }
            k = scan();
            if (k != K_NONE) {
                if (bl_dark)
                    bl_swallow = 1;
                bl_wake();
                ps_kick();
            } else {
                static const uint16_t bl_lim[4] = { 1875, 3750, 0, 937 };      /* in key scans of 16 ms */
                bl_swallow = 0;
                if (bl_lim[bl_i] && !bl_dark && in_menu != SCR_SPEC && in_menu != SCR_HUNT && in_menu != SCR_RANGE && in_menu != SCR_SMTR
                    && in_menu != SCR_FLAP && in_menu != SCR_GPS && in_menu != SCR_WPT && in_menu != SCR_SAT
                    && ++bl_idle >= bl_lim[bl_i]) {
                    bl_dark = 1;
                    R32(GPIOA + BRR) = LCD_BL;
                }
            }
            if (bl_swallow)
                k = K_NONE;
            if (k == last) {
                if (stable < 255u) stable++;
            } else {
                if (hold_key != K_NONE && last == hold_key && !klock)   /* let go early: the key's normal press */
                    on_key(hold_key);
                hold_key = K_NONE;
                last = k;
                stable = 0;
            }
            /* Keys that do something else when held 0.7 s on the home screen: # the offset screen, * locks and
               unlocks the keys, Back turns reverse on and off. Their normal press then acts when they are let go. */
            if (stable == 2u && in_menu == SCR_HOME && !nb_left && !wx_alarm
                && (k == K_STAR || ((k == K_HASH || k == K_BACK || k == K_P1 || k == K_P2) && mode != M_FM && !nentry && !klock)
                    || ((k == K_SIDE0 || (k == K_SIDE1 && stu_key[3])) && !klock)))   /* 8.5: the lower side key held: the channel menu (or Studio's job for it) */
                hold_key = k;
            else if (klock && !wx_alarm) {        /* locked: only the talk button and holding * do anything */
                if (k != K_NONE && stable == 2u) {
                    const char *t = "Locked: hold *";
                    if (stu_fl) {                  /* 8.5: Studio's owner line, if there is one */
                        char *o = xr(STU_BASE + 0x40u, 16, 0);
                        o[15] = 0;
                        if (o[0])
                            t = o;
                    }
                    note(t);
                }
            } else if (k != K_NONE && k != K_MULTI && (stable == 2u || (stable >= 30u && (k == K_UP || k == K_DOWN) && !(stable & 3u))))
                on_key(k);
            if (hold_key != K_NONE && stable >= 45u) {
                uint32_t h = hold_key;
                hold_key = K_NONE;
                if (h >= K_SIDE0)
                    side_act(stu_key[h - K_SIDE0 + 2u] ? stu_key[h - K_SIDE0 + 2u] : 0x85u);
                else
                    side_act(h == K_HASH ? 0x82u : h == K_STAR ? 0x80u : h == K_P1 ? 5u : h == K_P2 ? 0x86u : 0x81u);   /* 8.5: P1 held dual watch, P2 held TX power */
            }
        }

        if (gps_on) {
            gps_poll();
            if (gps_new && (tick & 127u) == 0) {
                if (in_menu == SCR_GPS)
                    gps_draw();
                else if (in_menu == SCR_WPT)
                    wp_draw();
                else if (in_menu == SCR_RPT) {     /* at the first fix, then every five seconds */
                    gps_new = 0;
                    if (g_fix != rp_fixed || up_s - rp_seen >= 5u) {
                        rp_seen = up_s;
                        rp_draw();
                    }
                }
                else if (in_menu == SCR_SAT) {     /* once a second while following, every five in the list */
                    uint32_t n = utc_now();
                    gps_new = 0;
                    if (n != st_seen && (st_track || n - st_seen >= 5u)) {
                        st_seen = n;
                        if (st_track)
                            st_follow();
                        else
                            st_list();
                    }
                }
                else if (in_menu == SCR_HOME) {
                    gps_new = 0;
                    draw_gps_home();
                }
            }
        }
        if (in_menu == SCR_SNAKE)
            sn_tick();
        if (in_menu == SCR_PAC)
            pm_tick();
        if (in_menu == SCR_FLAP)
            fl_tick();
#if !WX_PAGER
        if (in_menu == SCR_TET)
            tr_tick();
#endif
        bt_tick();
        if (nb_left && !--nb_left && in_menu == SCR_HOME)
            home_draw();                           /* the message banner has had its time */
        if (in_menu == SCR_TEXT) {
            if (!txing && !ptt)
                t_poll();
        } else if (in_menu == SCR_SPEC || in_menu == SCR_RANGE) {
            if (!txing && !ptt) {
                if (in_menu == SCR_SPEC)
                    spec_step();
                else
                    rg_tick();
            }
        } else if (mode != M_FM && !txing) {
            static uint32_t sub;
            if (ps_sleep) {                        /* battery saver: the radio chip naps */
                if (++sub >= 10u) {
                    sub = 0;
                    if (!--ps_sleep)
                        ps_wake();
                }
            } else {
            if (in_menu == SCR_HOME && !scanning && !dual && !ptt && !wx_ph) {
                if (!t_armed)                      /* texts heard on home too: modem on the current frequency */
                    t_bg_arm();
                t_poll();
            } else
                t_bg_stop();
            if (++sub >= 10u) {
                sub = 0;
                if (ps_skip)
                    ps_skip = 0;
                else if (wx_ph)
                    wx_step();
                else {
                    static uint8_t rf_chk;
                    if (++rf_chk >= 25u) {         /* 8.4c: about twice a second: does the chip still hold its set-up? */
                        rf_chk = 0;
                        if (rf_read(0x10) != (cp4819 ? 0x007Au : 0x0318u)) {   /* no: it was reset (power dip?): again */
                            rf_start();
                            rf_tune();
                            note("Radio chip set up again");
                        }
                    }
                    listen();
                    if (in_menu == SCR_HOME)
                        vo_step();
                    wx_step();
                    ps_step();
                    if (in_menu == SCR_HUNT)
                        hunt_update();
                    else if (in_menu == SCR_SMTR)
                        sm_update();
                }
            }
            }
        } else if (!txing) {                       /* FM broadcast: keep an ear on the other side */
            static uint32_t fsub;
            if (++fsub >= 10u) {
                fsub = 0;
                fm_watch();
            }
        }

        if ((tick & 2047u) == 0 && !txing) {      /* battery about every four seconds */
            uint32_t was = batt_bar();
            batt_read();
            if (batt_bar() != was)
                draw_status();
        }
        if ((tick & 127u) == 0 && in_menu == SCR_FC)
            fc_update();
        if ((tick & 255u) == 0) {
            draw_meter_text();
            if (bt_link)                           /* the computer's live view: about twice a second */
                bt_status();
            if ((tick & 511u) == 0) {
                up_s++;
                if (theme == THEME_AU_LIGHT && in_menu == SCR_HOME && !nb_left)
                    light_clock();
                ap_tick();
                if (!txing && !ptt && in_menu != SCR_SPEC && in_menu != SCR_RANGE && in_menu != SCR_TEXT)
                    set_tick();
                if (!bt_link) {
                puts_("#st m=");
                put('0' + mode);
                puts_(" f=");
                put_hex(mode == M_FM ? fm : freq, 8);
                puts_(" rssi=");
                put_hex(rssi, 3);
                puts_(" open=");
                put('0' + is_open);
                puts_(" sq=");
                put('0' + sql);
                puts_(" tx=");
                put('0' + txing);
                puts_(" bat=");
                put_hex(batt, 2);
                if (gps_on) {
                    puts_(" gps=");
                    put_hex(gps_bytes, 6);
                    put('/');
                    put_hex(gps_lines, 4);
                    put('/');
                    put_hex(gps_bad, 4);
                    put(g_fix ? 'F' : '-');
                }
                eol();
                }
            }
        }
    }
}
