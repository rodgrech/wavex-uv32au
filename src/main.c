/* uv32-fw: experimental AU firmware 6.8 for the Baofeng UV-32. Loaded through the radio's update loader
 * at 0x08001000; the loader is not touched. Transmit exists from 0.2: only while the talk button
 * is held. AU policy is in au_policy.h; service TX is an explicit bench-build option.
 * The upstream RF chain is uncalibrated; the three-minute timeout remains enabled.
 *
 * Hardware facts are in ../docs/HARDWARE.md (taken from the factory program; receive, screen and keys
 * confirmed on the radio). The FM broadcast part follows the factory routines 0x0800889C
 * (start-up) and 0x0800DA6C (tune) and is not yet confirmed on the radio.
 */
#include <stdint.h>
#include "bt_name.h"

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

static void lcd_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color)
{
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
/* R7-inspired light-blue/white shared palette.
 * Previous palette from the design: background 0B0F14, text F2F5F7, secondary A9B4BE, cyan 2DD4BF, blue 3B82F6,
   green 22C55E, yellow FACC15, red EF4444 */
#define C_BG 0xD6FDu
#define C_BAR 0x1082u
#define C_TILE 0xFFFFu
#define C_TEXT 0x18C3u
#define C_DIM 0x5AEBu
#define C_FREQ 0x0418u
#define C_GREEN 0x0360u
#define C_RED 0xB800u
#define C_CYAN 0x0418u
#define C_BLUE 0x0418u
#define C_YEL 0x8BA0u
#define C_SEG 0xA57Bu
#define C_ORNG 0xA340u
#define C_PURP 0x5813u
#define C_GROUP 0xBDFBu
#define C_WALL 0xC67Bu
#define C_SELR 0xA5FBu
#define C_ONBAR 0xFFFFu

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

static uint32_t font_i, big_text;                 /* which font set is in use; small text drawn in the medium size */
#define F_BIG (*font_sets[font_i][0])
#define F_MED (*font_sets[font_i][1])
#define F_SML (*font_sets[font_i][big_text ? 1 : 2])
#define SML_W (big_text ? 11u : 8u)
#define F_S8 (*font_sets[font_i][2])               /* always the small size: the card layout needs it */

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
static void status_clock(void);
static void lcd_clear(void)                       /* the whole screen in the background colour */
{
    lcd_rect(0, 0, WIDTH, HEIGHT, C_BG);
    lcd_rect(0,0,WIDTH,22,C_BAR);
    status_clock();
}

/* one colour channel, a of 3 parts foreground */
static uint32_t mix(uint32_t f, uint32_t b, uint32_t a)
{
    return ((f * a + b * (3u - a)) * 171u) >> 9;
}

static void text(const Font *f, uint32_t x, uint32_t y, const char *s, uint32_t fg, uint32_t bg)
{
    uint32_t pal[4];
    for (uint32_t a = 0; a < 4; a++)
        pal[a] = (mix(fg >> 11, bg >> 11, a) << 11) | (mix((fg >> 5) & 63u, (bg >> 5) & 63u, a) << 5) | mix(fg & 31u, bg & 31u, a);
    for (; *s; s++, x += f->w) {
        uint32_t c = (uint8_t)*s - f->first, acc = 0, left = 0;
        if (c >= f->count)
            c = ' ' - f->first;
        if (x + f->w > WIDTH)
            break;
        const uint8_t *p = f->bits + c * f->stride;
        knob_poll();
        lcd_window(x, y, f->w, f->h);
        for (uint32_t n = (uint32_t)f->w * f->h; n; n--) {
            if (!left) {
                acc = *p++;
                left = 4;
            }
            uint32_t px = pal[(acc >> 6) & 3u];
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

/* The user's fully charged pack reads 174. Taking full as 8.4 V (two lithium cells), one count is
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
static uint8_t fm_meter_valid;
static uint32_t fm_meter_second, fm_meter_value;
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
    if(fm_byte(FM_DEV)){fm_stop();return 0;}
    fm_byte(reg);
    fm_start();                                   /* repeated start */
    if(fm_byte(FM_DEV | 1u)){fm_stop();return 0;}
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
#include "au_policy.h"
#ifndef AU_POCSAG_RX
#define AU_POCSAG_RX 0
#endif
static uint32_t poc_active;
/* The table is read through a pointer the compiler cannot see through, because the loader page may
   have replaced the list in the image. */
static inline const ChTab *chtab(void)
{
    const ChTab *p = &chtab_;
    __asm__ volatile("" : "+r"(p));
    return p;
}
#define chans (chtab()->c)
#define NCHAN (chtab()->n > CH_MAX ? CH_MAX : chtab()->n)
static const uint16_t steps[] = { 500, 625, 1250, 2500, 10000 };  /* 5, 6.25, 12.5, 25, 100 kHz in 10 Hz units */
static const char step_name[5][9] = { "5 kHz", "6.25 kHz", "12.5 kHz", "25 kHz", "100 kHz" };
#define NSTEPS 5u

static uint32_t mode, freq, ch, fm, sql, mon, rxm, step_i, scanning, is_open, rssi, ptt;
static uint32_t zone;
static uint32_t entry, nentry, hi, lo, scan_hold, scan_wait, meter_level;
static uint32_t vtone, tsq, tone_lost, menu_top;   /* CTCSS: tone for the VFO (0 = none, else 1..50), tone squelch on/off */
static uint32_t vc_n, vc_arr, sq_note;
static uint32_t ap_call, ap_ssid, ap_iv;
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
/* Repeater offsets typed on the radio: one half-word per channel (0..199) and two for the VFO (200 below
   300 MHz, 201 above: a +5 MHz typed on 70 cm must not follow the VFO to 2 m), in kHz
   + 0x8000; 0xFFFF = none typed (a channel then keeps the shift from the channel list, the VFO has none).
   Kept in their own flash page (0x0801F400): past the largest program the loader or an update writes
   (0x0801F000), before the waypoint and settings pages. */
#define OF_PAGE 0x0801F400u
#define OF_VFO  200u
#define OF_MAGIC 0x4F41u                           /* in the page's last half-word once it is ours */
static int32_t of_get(uint32_t i, int32_t dflt)    /* in 10 Hz, like the channel table's shift */
{
    uint32_t v = *(volatile const uint16_t *)(OF_PAGE + 2u * i);
    if (*(volatile const uint16_t *)(OF_PAGE + 1022u) != OF_MAGIC || v == 0xFFFFu)
        return dflt;
    return ((int32_t)v - 0x8000) * 100;
}
static int32_t ch_shift(uint32_t i)
{
    return of_get(i, chans[i].shift);
}
/* AU: use explicit repeater channels or a manually entered VFO offset. */
static int32_t ars(uint32_t f) { (void)f; return 0; }
static int32_t vfo_shift(void)
{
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
/* Register 0x36 for low / mid / high power: bias in the top byte, gain below. The factory takes the bias
   from per-radio calibration that has not been read; these are fixed, unmeasured steps. */
static const uint16_t pa_set[3] = { 0x28D7, 0x50FF, 0x80FF };
static uint32_t dual, dw_phase, dw_cnt, dw_hit, dw_hold;   /* dual watch: see listen() */
static uint32_t gps_keep, gps_on, tz12, tz_fixed;                    /* GPS on all the time; running now; time zone + 12 hours */
static void gps_start(void);
static void gps_stop(void);
static struct { uint32_t mode, ch, freq; } other;   /* the side (A or B) that is not in use */
static const uint16_t themes[] = { 0x0418, 0x03AA, 0x9B80, 0x4208, 0x5813 };
#define C_ACCENT ((uint32_t)themes[theme])

#define TXLED     (1u << 6)                       /* PC6: red lamp */
#define TX_LIMIT  11250u                          /* key scans of 16 ms: 3 minutes */
/* The frequency a press of the talk button would transmit on: the channel's repeater shift applied,
   or in VFO the VFO offset (both can be typed: hold #). The transmit rules below check this frequency. */
static uint32_t tx_freq(void)
{
    return mode == M_CH ? freq + (uint32_t)ch_shift(ch) : mode == M_VFO ? freq + (uint32_t)vfo_shift() : freq;
}

/* Channel mode takes precedence; Auto remains available for legacy rows/VFO. */
static uint32_t channel_zone(uint32_t i)
{
    uint32_t z = chans[i].flags >> 6;
    return z ? z : ((chans[i].flags >> 4) & 3u) == 3u ? 5u : 4u;
}
static uint32_t zone_has(uint32_t i) { return !zone || zone == channel_zone(i); }
#define ZONE_COUNT 6u
static const char *const zone_names[ZONE_COUNT]={"All channels","UHF CB","RFS","Marine","Amateur","Aviation"};
static const char *const zone_short[ZONE_COUNT]={"ALL","CB","RFS","MAR","HAM","AIR"};
static uint32_t zone_position(uint32_t index)
{
    if(index>=NCHAN || !chans[index].f || !zone_has(index)) return 0;
    uint32_t n=0;
    for(uint32_t i=0;i<=index;i++) if(chans[i].f && zone_has(i)) n++;
    return n;
}
static uint32_t zone_index(uint32_t position)
{
    for(uint32_t i=0;i<NCHAN;i++)
        if(chans[i].f && zone_has(i) && position && !--position) return i;
    return NCHAN;
}
static uint32_t receive_mode(void)
{
    if(poc_active)return 1u; /* paging must not inherit an aviation/AM channel mode */
    uint32_t cm = mode == M_CH ? (chans[ch].flags >> CH_MODE_SHIFT) & 3u : 0;
    return cm ? cm : rxm;
}
static uint32_t is_am(void)
{
    uint32_t m = receive_mode();
    return m == 3u || (!m && freq >= 10800000u && freq < 13700000u);
}
static uint32_t tx_band_ok(uint32_t f)
{
    return au_tx_allowed(freq, f, mode == M_CH,
                         mode == M_CH ? chans[ch].flags : 0, is_am());
}
static uint32_t tx_ok(void)
{
    return !poc_active && mode != M_FM && tx_band_ok(tx_freq());
}
static uint32_t signalling_ok(void)
{
    return tx_ok() && au_amateur(freq) && au_amateur(tx_freq());
}

/* The CTCSS tone in use: the channel's own in channel mode, the chosen one in VFO. 0 = none. */
static uint32_t cur_tone(void)
{
    uint32_t t = mode == M_CH ? chans[ch].tone : mode == M_VFO ? vtone : 0;
    return t <= 50u ? t : 0;
}

/* Auto tone: while a signal is heard, the chip's measure of its sub-tone (register 0x68: bit 15 clear =
   found, low 13 bits = Hz x 20.65) is matched to the 50 standard tones; three equal looks in a row and it
   is kept for that frequency. Transmit then sends it when the channel or VFO has no tone of its own. */
static uint32_t at_tone, at_f, at_last, at_hits, at_tick;
static uint32_t tx_tone(void)
{
    uint32_t t = cur_tone();
    if (!t && au_amateur(freq) && at_tone && at_f == freq && mode != M_FM && !(mode == M_CH && chans[ch].dcs))
        t = at_tone;
    return t;
}

#include "radio_chip.h"
#include "radio_squelch.h"
static void rf_audio(uint32_t on)
{
    uint32_t af=!on?0u:cp4819&&is_am()?7u:1u;
    rf_write(0x47,(cp4819?0x6040u:0x6042u)|(af<<8));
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

/* What the factory receive set-up (0x0800E2E8) writes, in its order. */
static void rf_tune(void)
{
    rf_write(0x37,cp4819?0x1F0Fu:0x9F1Fu);
    rf_write(0x30, 0x0000);
    rf_freq(freq);
    rf_write(0x48,0xB000u|(40u<<4)|(aud_lv==1u?5u:aud_lv==2u?15u:9u));
    rf_write(0x43, receive_mode() == 2u ? 0x4048u : 0x3028u);  /* narrow receive filter for NFM (the factory's two values) */
    sq_set(freq);
    if (tsq && cur_tone()) {                      /* tone squelch: the chip is told which tone to look for */
        const uint16_t *t = tone_regs[cur_tone() - 1u];
        rf_write(0x51, t[1]);
        rf_write(0x07, t[2]);
        rf_write(0x07, t[3]);
        rf_write(0x52, t[4]);
    } else {
        rf_write(0x51, 0x9000);
        rf_write(0x07, 0x0471);
        rf_write(0x07, 0x21CD);
        rf_write(0x52, 0x0049);
    }
    tone_lost = 0;
    if(!cp4819&&am_on!=is_am()) {
        am_on=(uint8_t)is_am();
        rf_write(0x31,(rf_read(0x31)&0xFFFEu)|am_on);
        rf_write(0x42,am_on?0x6F5Cu:0x6B5Au);
        rf_write(0x2A,am_on?0x7434u:0x7400u);rf_write(0x2B,am_on?0x0500u:0);
    }
    if(!cp4819){rf_write(0x25,0xADA0);rf_write(0x30,0x0200);}
    rf_write(0x30, 0xBFF1);
    R32(GPIOC + BRR) = RX_A | RX_B | TX_A | TX_B;
    R32(GPIOC + BSRR) = freq < 30000000u ? RX_A : RX_B;     /* PC0 = VHF path, confirmed on the radio */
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
    rf_chip_start();rf_audio(0);
}

/* Transmit on: the factory sequence (0x0800E4B4 -> 0x0800F7C0) for a plain FM channel without tones. */
static void t_bg_stop(void);
#include "tx_audio.h"
static uint32_t tx_start(void)
{
    if (!tx_ok() || (tx_plain_ && !signalling_ok()))
        return 0;
    t_bg_stop();                                   /* background text listening off before talking */
    uint32_t f = tx_freq();
    scanning = 0;
    dw_phase = 0;
    if (is_open)
        squelch(0);
    R32(GPIOC+BRR)=SPK;rf_audio(0);
    if(!cp4819)tx_audio_prepare();
    if(!cp4819){rf_write(0x42,0x6B5A);rf_write(0x2A,0x7400);rf_write(0x2B,0);}
    am_on=0;
    rf_write(0x70, 0x0000);
    R32(GPIOC + BRR) = RX_A | RX_B | TX_A | TX_B;
    rf_write(0x37,cp4819?0x1D0Fu:0x9D1Fu);
    rf_write(0x30, 0x0000);
    rf_freq(f);
    rf_write(0x43, 0x3028);
    if(cp4819){rf_write(0x40,0x34EA);rf_band=0xFFu;}
    else rf_write(0x30,rf_read(0x30)|4u);
    rf_write(0x51, 0x0000);
    rf_write(0x52, rf_read(0x52) & 0x1FFFu);
    rf_write(0x51, 0x0000);
    if (tx_plain_)
        ;
    else if (mode == M_CH && chans[ch].dcs) {     /* DCS: the standard 23-bit code word; register layout as the
                                                     factory routine writes it (0x51, 0x07 = 134.4 Hz rate, two
                                                     halves into 0x08). Experimental. */
        uint32_t data = 0x800u | chans[ch].dcs, g = data << 11;
        for (int32_t i = 11; i >= 0; i--)
            if (g & (1u << (i + 11)))
                g ^= 0xC75u << i;
        rf_write(0x51, 0xA0B3);
        rf_write(0x07, 0x0AD7);
        rf_write(0x08, data);
        rf_write(0x08, 0x8000u | (g & 0x7FFu));
    } else if (tx_tone()) {                       /* sub-tone, as the factory routine 0x08002358 sets it */
        const uint16_t *t = tone_regs[tx_tone() - 1u];
        rf_write(0x51, t[1]);
        rf_write(0x07, t[2]);
        rf_write(0x07, t[3]);
        rf_write(0x52, t[4]);
    }
    if(cp4819)rf_write(0x7D,(rf_read(0x7D)&0xFFC0u)|mic_gain);
    else rf_write(0x30,0x0200);
    rf_write(0x30,0xC1FE);
    if(cp4819)rf_write(0x50,0x3B18);
    rf_write(0x36, pa_set[txp]);
    R32(GPIOC + BSRR) = (f < 30000000u ? TX_B : TX_A) | TXLED;      /* factory: PC2 for VHF, PC1 for UHF */
    txing = 1;
    tx_scans = 0;
    return 1;
}

static void tx_stop(void)
{
    rf_write(0x36, 0x007F);                       /* power stage off first */
    R32(GPIOC + BRR) = TX_A | TX_B | TXLED;
    rf_write(0x30, 0x0000);
    txing = 0;
    rf_tune();
}

static uint32_t fmw_off, fmw_open, fmw_hi, fmw_lo, fmw_hold;   /* FM watch: off (setting), a voice on the other side is playing */
static void fm_watch_arm(void);
static void fm_tune(void)
{
    fm_meter_valid=0;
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
    fm_dev=0;fm_write(0x02,0x0002);
    if(fm_nak){fm_dev=1;fm_write(0x02,0x0002);}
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
#define rcard(x, y, w, h, c) lcd_rect(x, y, w, h, c)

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
    lcd_rect(148, 5, 23, 12, C_ONBAR);
    lcd_rect(171, 8, 2, 6, C_ONBAR);
    lcd_rect(149, 6, 21, 10, C_BAR);
    if (batt)
        lcd_rect(150, 7, w > 19u ? 19u : w, 8, w > 5u ? C_ONBAR : 0xF904u);
}

static uint32_t g_fix;
static void local_time(char *out);
static uint32_t us_dst(void);
static uint32_t s_level(void);
static void draw_bars(uint32_t level)              /* four signal bars in the status bar */
{
    for (uint32_t i = 0; i < 4; i++)
        lcd_rect(124 + i * 5u, 13 - i * 2u, 3, 4 + i * 2u, level > i * 3u ? C_ONBAR : C_SEG);
}

static uint32_t bt_on, bt_link, nb_left;           /* Bluetooth setting / phone connected; message banner time */
static uint32_t bt_editing;
static void bt_name_editor_draw(void);
static char bt_name[16];                           /* the module's name, as the page reports it */
static uint32_t text_hush;                         /* listen turns: a text is arriving, keep the speaker shut */
static void bt_route(uint32_t on);
static void bt_power(void);

static void bt_check(void);
static void menu_draw(void);
static void on_key(uint32_t k);
static void sm_open(void);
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
static void of_open(void);
static void bt_rune(uint32_t x, uint32_t y, uint32_t sc, uint32_t color)   /* the Bluetooth mark, 7 x 13 times sc */
{
    static const uint8_t rune[13] = { 8, 12, 10, 73, 42, 28, 8, 28, 42, 73, 10, 12, 8 };
    for (uint32_t r = 0; r < 13u; r++)
        for (uint32_t c = 0; c < 7u; c++)
            if (rune[r] & (64u >> c))
                lcd_rect(x + c * sc, y + r * sc, sc, sc, color);
}
/* Reserved right-hand clock, also drawn by lcd_clear for every screen. */
static void status_clock(void)
{
    char b[10];
    local_time(b);
    if(b[0]=='-') {b[0]='-';b[1]='-';b[2]=':';b[3]='-';b[4]='-';}
    b[5]=0;
    lcd_rect(180,0,60,22,C_BAR);
    text(&F_S8,192,2,b,C_ONBAR,C_BAR);
}
static void status_top(uint32_t level)
{
    lcd_rect(104,4,9,15,C_BAR);
    if(bt_on) bt_rune(105,5,1,bt_link?0x5DFFu:0xAD55u);
    batt_icon();draw_bars(level);status_clock();
}

static uint32_t pill(uint32_t x, const char *s, uint32_t c)
{
    uint32_t w = slen(s) * 11u + 14u;
    rcard(x, Y_CHIP, w, 28, c);
    text(&F_MED, x + 7u, Y_CHIP + 3u, s, c==C_GROUP?C_TEXT:C_ONBAR, c);
    return x + w + 6u;
}

static void draw_status(void)
{
    uint32_t x;
    if (in_menu || nb_left)
        return;
    status_top(mode == M_FM ? 0 : s_level());
    {                                              /* GPS: a map pin, green with a fix, hidden with the GPS off */
        static const uint8_t pw[10] = { 4, 8, 10, 10, 10, 8, 6, 4, 2, 2 };
        uint32_t c = !gps_on ? C_BAR : g_fix ? C_GREEN : C_DIM;
        for (uint32_t i = 0; i < 10; i++)
            lcd_rect(88 + 5u - pw[i] / 2u, 5 + i, pw[i], 1, c);
        if (gps_on)
            lcd_rect(91, 8, 4, 3, C_BAR);
    }
    /* the pills inside the card: mode, squelch, scan / dual / side */
    lcd_rect(14, Y_CHIP, 214, 28, C_TILE);
    ln_clear(21);
    if (mode == M_FM)
        ln_str(0, "FM RADIO");
    else if (mode == M_CH) {
        ln_str(0, "CH");
        ln_num(3, zone_position(ch), 3, '0');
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
        x = pill(x, scanning ? "SCAN" : dual ? "DUAL" : mode == M_CH ? zone_short[zone] : ab ? "B" : "A", scanning || dual ? C_GREEN : C_GROUP);
    }
}

/* The saved channel on (or within 1.25 kHz of) frequency f, plus one; 0 if none. GMRS beats FRS. */
static uint32_t chan_at(uint32_t f)
{
    uint32_t hit = 0;
    for (uint32_t i = 0; i < NCHAN; i++) {
        uint32_t d = chans[i].f > f ? chans[i].f - f : f - chans[i].f;
        if (d < 125u && (!hit || chans[i].name[0] == 'G'))
            hit = i + 1u;
    }
    return hit;
}

static void name_put(uint32_t color)              /* ln, left in the card where the name goes */
{
    uint32_t n = 15;
    while (n && (ln[n - 1u] == ' ' || !ln[n - 1u])) n--;
    ln[n] = 0;
    lcd_rect(14, Y_NAME, 190, 40, C_TILE);
    if (n <= 11u) {
        /* Double the existing full alphabet: 11 names fit in 176 x 34 px.
         * The large frequency font contains digits only. */
        const Font *f = &F_S8;
        uint32_t pal[4];
        for (uint32_t a = 0; a < 4u; a++)
            pal[a] = (mix(color >> 11, C_TILE >> 11, a) << 11) |
                     (mix((color >> 5) & 63u, (C_TILE >> 5) & 63u, a) << 5) |
                     mix(color & 31u, C_TILE & 31u, a);
        for (uint32_t i = 0; i < n; i++) {
            uint32_t c = (uint8_t)ln[i] - f->first;
            if (c >= f->count) c = ' ' - f->first;
            const uint8_t *p = f->bits + c * f->stride;
            knob_poll();
            lcd_window(18u + i * 16u, Y_NAME, 16u, 34u);
            for (uint32_t y = 0; y < 34u; y++)
                for (uint32_t x = 0; x < 16u; x++) {
                    uint32_t bit = (y >> 1) * 8u + (x >> 1);
                    uint32_t px = pal[(p[bit >> 2] >> (6u - ((bit & 3u) << 1))) & 3u];
                    wr_byte(px >> 8);
                    wr_byte(px & 0xFFu);
                }
            R32(GPIOC + BSRR) = LCD_CS;
        }
    } else
        text(&F_MED, 18, Y_NAME + 5u, ln, color, C_TILE);
}

static void draw_name(void)
{
    if (in_menu)
        return;
    uint32_t color = C_TEXT;
    ln_clear(21);
    if (txing || ptt) {
        ln_str(0, txing ? "Transmit" : tx_spent ? "3 minute limit" : "No TX here");
        if (txing)
            ln_str(9, txp == 0 ? "low" : txp == 1 ? "mid" : "high");
        color = C_RED;
    } else if (nentry)
        ln_str(0, mode==M_CH?"Select channel":"Type frequency");
    else if (mode == M_CH) {
        ln_str(0, chans[ch].name);                 /* the channel's name, in the accent colour as before */
    }
    else if (mode == M_VFO) {
        uint32_t c = chan_at(freq);
        if (c)
            ln_str(0, chans[c - 1u].name);
        else
        {
            ln_str(0, "VFO ");
            ln_str(4, step_name[step_i]);
            color = C_DIM;
        }
    } else if (fmw_open) {                         /* FM paused: who is talking on the other side */
        uint32_t c = other.mode == M_CH ? other.ch + 1u : chan_at(other.freq);
        ln_str(0, ab ? "A: " : "B: ");
        ln_str(3, c ? chans[c - 1u].name : "VFO");
        color = C_GREEN;
    } else
        ln_str(0, "FM broadcast");
    name_put(color);
}

static void draw_freq(void)
{
    if (in_menu)
        return;
    if(mode==M_CH) {
        lcd_rect(14,Y_FREQ,214,23,C_TILE);
        if(nentry) {
            ln_clear(16);ln_str(0,"Channel ");ln_num(8,entry,nentry,'0');
            for(uint32_t i=nentry;i<3u;i++) ln[8u+i]='_';
            ln[11]=0;text(&F_MED,18,Y_FREQ,ln,C_ACCENT,C_TILE);
        } else text(&F_MED,18,Y_FREQ,zone_names[zone],C_DIM,C_TILE);
        return;
    }
    uint32_t r, mhz, small = 0, want = mode == M_FM ? 4u : 6u;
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
            uint32_t at = mode == M_FM ? (i < 3 ? i + 1 : 5) : (i < 3 ? i : i + 1);
            ln[at] = i < nentry ? d[i] : '-';
        }
        ln[mode == M_FM ? 4 : 3] = '.';
    } else if (mode == M_FM) {
        mhz = udiv(fm, 10, &r);
        ln_num(1, mhz, 3, ' ');
        ln[4] = '.';
        ln[5] = (char)('0' + r);
    } else {
        mhz = udiv(freq, 100000, &r);
        ln_num(0, mhz, 3, ' ');
        ln[3] = '.';
        ln_num(4, udiv(r, 10, &small), 4, '0');
    }
    (void)small;
    lcd_rect(14, Y_FREQ, 214, 23, C_TILE);
    text(&F_MED, 18, Y_FREQ, ln, nentry ? C_ACCENT : C_DIM, C_TILE);
    text(&F_S8, 126, Y_FREQ + 3u, "MHz", C_DIM, C_TILE);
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
        ln_str(0, is_am() ? "AM" : receive_mode() == 2u ? "NFM" : "FM");
        if (mode == M_CH) {
            const Chan *c = &chans[ch];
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
        } else {
            int32_t sh = vfo_shift();
            if (sh)                                 /* the offset in MHz, as for channels */
                of_short(3, sh);
            else
                ln_str(4, freq < 30000000u ? "VHF" : "UHF");
            if (tx_tone()) {
                uint32_t r, hz = udiv(tone_regs[tx_tone() - 1u][0], 10, &r);
                ln[8] = vtone && vtone <= 50u ? 'T' : 'A';
                ln_num(9, hz, 3, ' ');
                ln[12] = '.';
                ln[13] = (char)('0' + r);
            }
        }
        if (tsq && cur_tone())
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
    return !poc_active&&!sq_classic&&!is_open&&!mon&&sql&&mode!=M_FM?0u:s_of(rssi);
}

/* FM chip RSSI is a relative 0..12 scale, not the main receiver's dBm scale. */
static uint32_t fm_level(void)
{
    if(!fm_meter_valid || fm_meter_second!=up_s){
        uint32_t v=(fm_read(0x0B)>>9)&0x7Fu,r;
        fm_meter_value=v<12u?0u:v>=60u?12u:udiv(v-12u,4u,&r);
        fm_meter_second=up_s;fm_meter_valid=1;
    }
    return fm_meter_value;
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
    if (mode == M_FM) {
        ln_clear(8);ln[0]='F';ln[1]='M';ln[2]=' ';ln_num(3,fm_level(),2,' ');ln[5]=0;
        text(&F_S8,18,Y_INFO,ln,C_DIM,C_TILE);return;
    }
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
    lcd_rect(210, Y_NAME + 7u, 12, 8, c);
    lcd_rect(212, Y_NAME + 5u, 8, 12, c);
}

/* The other side, small, at the bottom: "B 146.520 2M CALL". */
static void draw_other(void)
{
    uint32_t r, f = other.mode == M_CH ? chans[other.ch].f : other.freq, mhz;
    if (in_menu)
        return;
    rcard(6, 204, 228, 72, C_TILE);
    text(&F_S8, 18, 209, ab ? "SIDE A" : "SIDE B", C_DIM, C_TILE);
    ln_clear(21);
    mhz = udiv(f, 100000, &r);
    ln_num(0, mhz, 3, ' ');
    ln[3] = '.';
    ln_num(4, udiv(r, 100, &r), 3, '0');
    ln_str(9, other.mode == M_CH ? chans[other.ch].name : "VFO");
    ln[18] = 0;
    text(&F_MED, 18, 227, ln, C_TEXT, C_TILE);
    text(&F_S8, 18, 252, other.mode == M_CH && chans[other.ch].tone ? "FM  TONE" : "FM", C_DIM, C_TILE);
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
static void retune(void)
{
    if (mode == M_FM) {
        R32(GPIOC + BRR) = SPK;
        fm_tune();
    } else {
        if (mode == M_CH)
            freq = chans[ch].f;
        rf_tune();
    }
    draw_freq();
    draw_name();
    draw_info();
}

static void bump(uint32_t up)
{
    entry = nentry = 0;
    if (mode == M_CH) {
        uint32_t tries = NCHAN;
        do
            ch = up ? (ch + 1 < NCHAN ? ch + 1 : 0) : (ch ? ch - 1 : NCHAN - 1);
        while ((!zone_has(ch) || (scanning && (chans[ch].flags & CH_SKIP))) && --tries);     /* a scan passes over channels marked "skip" */
    }
    else if (mode == M_VFO) {
        uint32_t s = steps[step_i];
        if (up)
            freq = freq + s < 60000000u ? freq + s : 10000000u;
        else
            freq = freq - s >= 10000000u ? freq - s : 60000000u - s;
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

static void set_mode(uint32_t m)
{
    entry = nentry = 0;
    scanning = 0;
    if (mode == M_FM)
        fm_off();
    mode = m;
    if (m == M_FM)
        fm_on();
    else {
        if (m == M_CH) {
            if(zone && !zone_has(ch)) zone=channel_zone(ch);
            freq = chans[ch].f;
        }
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
#define SET_MAGIC 0x5541u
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
    w[1] = (uint16_t)(sql | (step_i << 4) | (theme << 8) | (ab << 12));
    w[2] = (uint16_t)(m | (other.mode << 4) | (dual << 9) | (font_i << 10) | (big_text << 12) | (gps_keep << 13) | (txp << 14));
    w[3] = (uint16_t)ch;
    w[4] = (uint16_t)other.ch;
    w[5] = (uint16_t)fm;
    w[6] = (uint16_t)freq;
    w[7] = (uint16_t)(freq >> 16);
    w[8] = (uint16_t)other.freq;
    w[9] = (uint16_t)(other.freq >> 16);
    w[10] = (uint16_t)(tz12 | (fmw_off << 5) | (rxm << 6) | (zone << 8) | (tz_fixed << 11) | (sq_classic << 12) | (aud_lv << 13) | 0x8000u);
    w[11] = (uint16_t)(prio | (ap_ssid << 8) | (ap_iv << 12));
    w[13] = (uint16_t)ap_call;
    w[14] = (uint16_t)(ap_call >> 16);
    w[12] = (uint16_t)(vtone | (tsq << 8) | (bl_i << 9) | (no_speak << 11) | (bt_on << 12));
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
    f = w[6] | ((uint32_t)w[7] << 16);
    of = w[8] | ((uint32_t)w[9] << 16);
    if ((w[1] & 15u) <= 9u) sql = w[1] & 15u;
    if (((w[1] >> 4) & 15u) < NSTEPS) step_i = (w[1] >> 4) & 15u;
    if (((w[1] >> 8) & 15u) < sizeof themes / sizeof themes[0]) theme = (w[1] >> 8) & 15u;
    ab = (w[1] >> 12) & 1u;
    dual = (w[2] >> 9) & 1u;
    if (((w[2] >> 10) & 3u) < NFONTS) font_i = (w[2] >> 10) & 3u;
    big_text = (w[2] >> 12) & 1u;
    gps_keep = (w[2] >> 13) & 1u;
    if ((w[2] >> 14) <= 2u) txp = w[2] >> 14;
    if ((w[10] & 31u) <= 26u) tz12 = w[10] & 31u;
    tz_fixed=(w[10]>>11)&1u;
    if(!(w[10]&0x8000u))sql=2; /* first factory-squelch migration */
    sq_classic=(w[10]>>12)&1u;aud_lv=(uint8_t)(((w[10]>>13)&3u)<=2u?((w[10]>>13)&3u):0u);
    rxm = (w[10] >> 6) & 3u;
    zone = ((w[10] >> 8) & 7u) <= 5u ? (w[10] >> 8) & 7u : 0;
    fmw_off = (w[10] >> 5) & 1u;
    if ((w[11] & 0xFFu) <= NCHAN) prio = w[11] & 0xFFu;
    ap_ssid = (w[11] >> 8) & 15u;
    if ((w[11] >> 12) <= 5u) ap_iv = w[11] >> 12;
    if (w[13] != 0xFFFFu || w[14] != 0xFFFFu) ap_call = w[13] | (uint32_t)w[14] << 16;
    if (ap_call >= 2565726409u) ap_call = 0;
    if ((w[12] & 0xFFu) <= 50u && (w[12] >> 13) == 0) {
        no_speak = (w[12] >> 11) & 1u;
        bt_on = (w[12] >> 12) & 1u;
        vtone = w[12] & 0xFFu;
        tsq = (w[12] >> 8) & 1u;
        bl_i = (w[12] >> 9) & 3u;
    }
    if (w[3] < NCHAN) ch = w[3];
    if (w[4] < NCHAN) other.ch = w[4];
    if (w[5] >= 875u && w[5] <= 1080u) fm = w[5];
    if (f >= 10000000u && f < 60000000u) freq = f;
    if (of >= 10000000u && of < 60000000u) other.freq = of;
    mode = (w[2] & 15u) == M_VFO ? M_VFO : M_CH;
    other.mode = ((w[2] >> 4) & 15u) == M_VFO ? M_VFO : M_CH;
    if (mode == M_CH)
        freq = chans[ch].f;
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

static void set_commit(void)
{
    uint16_t w[SET_WORDS];
    if(txing||ptt||poc_active)return;
    set_pack(w);
    for(uint32_t i=0;i<SET_WORDS;i++)if(w[i]!=set_saved[i]){set_save();return;}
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
    if (++set_quiet >= 5u) {
        set_quiet = 0;
        set_save();
    }
}

static void ab_switch(void);
/* ---- tools: signal hunter and spectrum ----------------------------------------------------------- */
enum { SCR_HOME, SCR_MENU, SCR_HUNT, SCR_SPEC, SCR_APPS, SCR_GPS, SCR_RANGE, SCR_WPT, SCR_TEXT, SCR_DTMF, SCR_SAT, SCR_APRS, SCR_SMTR, SCR_OFFS, SCR_POC, SCR_ZONES };   /* values of in_menu: which screen is up */
static void set_mode(uint32_t m);
static void home_draw(void);
static void zones_open(void);
static void move(uint32_t up);
static uint32_t hunt_peak, hunt_div;
#define SP_BINS 110u
#define SP_X    10u
#define SP_TOP  96u
#define SP_H    130u
static uint32_t sp_center, sp_i, sp_wait, sp_best, sp_best_f, sp_peak, sp_peak_rssi, sp_home, sp_step, sp_sonde;

static void tool_bar(const char *title)
{
    lcd_clear();status_top(s_level());
    char label[12];uint32_t n=0;
    for(;n<11u && title[n];n++)label[n]=title[n];
    label[n]=0;
    lcd_rect(0,0,100,22,C_BAR);
    text(&F_S8,8,2,label,C_ONBAR,C_BAR);
}

/* "146.520 MHz" at the given place */
static void freq_line_bg(uint32_t f,uint32_t y,uint32_t color,uint32_t bg)
{
    uint32_t r, mhz = udiv(f, 100000, &r);
    ln_clear(16);
    ln_num(0, mhz, 3, ' ');
    ln[3] = '.';
    ln_num(4, udiv(r, 10, &r), 4, '0');
    ln_str(9, "MHz");
    text(&F_MED, 18, y, ln, color, bg);
}

static void freq_line(uint32_t f,uint32_t y,uint32_t color) {freq_line_bg(f,y,color,C_BG);}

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
    rf_freq(f);sq_set(f);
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
    h = r > 50u ? (r - 50u) >> 1 : 0;
    if (h > SP_H) h = SP_H;
    lcd_rect(SP_X + sp_i * 2u, SP_TOP, 2, SP_H - h, C_BG);
    lcd_rect(SP_X + sp_i * 2u, SP_TOP + SP_H - h, 2, h, h > 60u ? C_RED : C_ACCENT);
    if (r > sp_best) {
        sp_best = r;
        sp_best_f = sp_freq(sp_i);
    }
    if (++sp_i >= SP_BINS) {                       /* sweep done: show its strongest bar */
        sp_i = 0;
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
    const char *nm = mode == M_FM ? "FM radio" : c ? chans[c - 1u].name : "VFO";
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
    sm_peak = sm_hold = 0;
    sm_shown = 0xFFFFu;
    sm_ray(sm_ang, 14, SM_LEN, C_ORNG, 3);
    half_disc(SM_CX, SM_CY, 9, 0x4208u, 1);
    sm_update();
}
static void sm_update(void)
{
    uint32_t v = mode == M_FM ? 0 : rssi, t = sm_angle(v), na, r, s, show;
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
    show = v | (s_of(sm_peak) << 9) | ((uint32_t)is_open << 14);
    if (show == sm_shown)
        return;
    sm_shown = show;
    ln_clear(16);                                  /* S9+20   -53 dBm */
    s = s_of(v);
    ln[0] = 'S';
    ln[1] = (char)('0' + (s > 9u ? 9u : s));
    if (s > 9u) { ln[2] = '+'; ln_num(3, (s - 9u) * 10u, 2, '0'); }
    ln[5] = 0;
    lcd_rect(0, 258, WIDTH, 24, C_BG);
    text_c(&F_MED, 258, ln, is_open ? C_GREEN : C_TEXT, C_BG);
    ln_clear(26);
    r = v / 2u;                                    /* dBm = level / 2 - 140 */
    r = r >= 140u ? 0u : 140u - r;
    ln[0] = '-';
    ln_num(1, r, r > 99u ? 3u : 2u, '0');
    na = r > 99u ? 4u : 3u;
    ln_str(na, " dBm   peak S");
    na += 13u;
    s = s_of(sm_peak);
    ln[na] = (char)('0' + (s > 9u ? 9u : s));
    if (s > 9u) { ln[na + 1u] = '+'; ln_num(na + 2u, (s - 9u) * 10u, 2, '0'); }
    lcd_rect(0, 288, WIDTH, 17, C_BG);
    text_c(&F_S8, 288, ln, C_DIM, C_BG);
}

#if AU_POCSAG_RX
static void poc_open(void);
static void poc_close(void);
#endif
static void tool_close(void)
{
#if AU_POCSAG_RX
    if (poc_active) poc_close();
#endif
    if (in_menu == SCR_TEXT)
        t_close();
    if ((in_menu == SCR_GPS || in_menu == SCR_WPT || in_menu == SCR_SAT || in_menu == SCR_APRS) && !gps_keep)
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
enum { MI_BT, MI_MODE, MI_OFFS, MI_SQL, MI_STEP, MI_DEMOD, MI_FMW, MI_MON, MI_SIZE, MI_COLOR, MI_BATT, MI_GPS, MI_TZ, MI_FONT, MI_CLOSE, MI_TONE, MI_TSQ, MI_BL, MI_SPEAK, MI_ZONE, MI_SQTYPE, MI_AUDIO, MI_CHIP,
#if AU_POCSAG_RX
MI_POC,
#endif
MI_COUNT, MI_BACKUP, MI_VOICE };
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
    static const char *const label[MI_COUNT] = { "Bluetooth", "Mode", "Offset", "Squelch", "Step", "Receive", "FM watch", "Monitor", "Size", "Colour", "TX power", "GPS", "Time zone", "Font", "Prio", "CTCSS", "Tone sq", "Light", "Speak", "Zones", "SQ type", "RX audio", "Radio chip",
#if AU_POCSAG_RX
"POCSAG RX",
#endif
};
    static const char *const color[] = { "Blue", "Teal", "Amber", "Slate", "Purple" };
    static const uint16_t ico[MI_COUNT] = { C_BLUE, C_BLUE, C_ORNG, C_BLUE, C_GREEN, C_RED, C_BLUE, C_DIM, C_PURP, C_ORNG, C_ORNG, C_BLUE, C_GREEN, C_DIM, C_RED, C_PURP, C_PURP, C_PURP, C_GREEN, C_BLUE };
    static const uint8_t glyph[MI_COUNT] = { 0, 0, 5, 1, 5, 6, 6, 3, 12, 16, 0, 7, 2, 14, 11, 10, 10, 17, 13, 2 };
    uint32_t sel = i == menu_i, bg = sel ? C_SELR : C_TILE, n = 0;
    const char *v = "";
    char num[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    uint32_t my = MENU_Y + (i - menu_top) * MENU_H;
    if (i < menu_top || i >= menu_top + MENU_ROWS)
        return;
    switch (i) {
#if AU_POCSAG_RX
    case MI_POC: v = "EXP"; break;
#endif
    case MI_ZONE: v = zone_names[zone]; break;
    case MI_SQTYPE:v=sq_classic?"Classic":"Factory";break;
    case MI_AUDIO:v=aud_lv==1u?"Low":aud_lv==2u?"High":"Normal";break;
    case MI_CHIP:v=rf_chip==0x4819u?"4819":rf_chip==0x4829u?"4829":"Unknown";break;
    case MI_MODE:  v = mode == M_CH ? "Channels" : mode == M_VFO ? "VFO" : "FM radio"; break;
    case MI_SQL:   num[0] = (char)('0' + sql); v = num; break;
    case MI_STEP:  v = step_name[step_i]; break;
    case MI_DEMOD: { static const char *const rn[4] = { "Auto", "FM", "NFM", "AM" }; v = rn[receive_mode() & 3u]; break; }
    case MI_MON:   v = mon ? "On" : "Off"; break;
    case MI_FMW:   v = fmw_off ? "Off" : "On"; break;
    case MI_SIZE:  v = big_text ? "Large" : "Normal"; break;
    case MI_COLOR: v = color[theme]; break;
    case MI_BATT:  v = txp == 0 ? "Low" : txp == 1 ? "Mid" : "High"; break;
    case MI_GPS:
        v = gps_keep ? "Always" : "App only";
        break;
    case MI_TZ:
        if (!tz_fixed && tz12 >= 2u && tz12 <= 7u) {           /* US zones by name: PST, PDT (switches by itself) ... */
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
    case MI_FONT:
        v = font_names[font_i];
        break;
    case MI_CLOSE:
        if (prio && prio <= NCHAN) {   /* first 7 letters */
            for (n = 0; n < 7u && chans[prio - 1u].name[n]; n++)
                num[n] = chans[prio - 1u].name[n];
            n = 0;
            v = num;
        } else
            v = "Off";
        break;
    case MI_TONE:
        if (vtone && vtone <= 50u) {
            uint32_t r, hz = udiv(tone_regs[vtone - 1u][0], 10, &r), q = udiv(hz, 100, &hz);
            num[0] = q ? (char)('0' + q) : ' ';
            num[1] = (char)('0' + udiv(hz, 10, &hz));
            num[2] = (char)('0' + hz);
            num[3] = '.';
            num[4] = (char)('0' + r);
            v = num;
        } else
            v = "Off";
        break;
    case MI_TSQ:   v = tsq ? "On" : "Off"; break;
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
        bt_rune(34, my + 11u, 2, C_ONBAR);          /* the real Bluetooth mark, twice size */
    else
        draw_icon(glyph[i], 29, my + 12u, C_ONBAR, ico[i]);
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
    if (i == 0u || i == 2u || i == 3u) {                      /* rows that do something: value and a chevron */
        row_val(38u + slen(lab[i]) * 11u, 196, my + 13u, v, fg, bg);
        text(&F_MED, 202, my + 13u, ">", C_DIM, bg);
    } else
        row_val(38u + slen(lab[i]) * 11u, 212, my + 13u, v, fg, bg);
}
static void bt_page_draw(void)
{
    if(bt_editing) {bt_name_editor_draw();return;}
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

static void menu_draw(void)
{
    if (bt_sub) {
        bt_page_draw();
        return;
    }
    lcd_clear();
    status_top(0);
    text_c(&F_MED, 26, "Settings", C_TEXT, C_BG);
    rcard(16, MENU_Y, 208, MENU_ROWS * MENU_H, C_TILE);
#if AU_EXTENDED_TX
    text_c(&F_S8,300,"6.10.1 MURS+220",C_DIM,C_BG);
#else
    text_c(&F_S8, 300, "UV-32 AU 6.10.1 R7 STYLE", C_DIM, C_BG);
#endif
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
static void vc_load(void);
static void menu_change(uint32_t more)
{
    switch (menu_i) {
#if AU_POCSAG_RX
    case MI_POC: poc_open(); return;
#endif
    case MI_ZONE: zones_open(); return;
    case MI_CHIP:break;
    case MI_SQTYPE:sq_classic^=1u;sq_set(freq);break;
    case MI_AUDIO:aud_lv=(uint8_t)(aud_lv<2u?aud_lv+1u:0u);if(mode!=M_FM)rf_tune();break;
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
        break;
    case MI_STEP:
        step_i = more ? (step_i + 1u < NSTEPS ? step_i + 1 : 0) : (step_i ? step_i - 1 : NSTEPS - 1u);
        break;
    case MI_DEMOD:                                /* CSV mode takes precedence for channel memories. */
        if (mode == M_CH && ((chans[ch].flags >> CH_MODE_SHIFT) & 3u)) break;
        rxm = (rxm + (more ? 1u : 3u)) & 3u;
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
        tz_fixed=0;
        tz12 = more ? (tz12 < 26u ? tz12 + 1 : 0) : (tz12 ? tz12 - 1 : 26u);
        break;
    case MI_TONE:                                 /* the tone used in VFO; channels keep their own */
        vtone = more ? (vtone < 50u ? vtone + 1u : 0) : (vtone ? vtone - 1u : 50u);
        if (mode != M_FM)
            rf_tune();
        break;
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
    case MI_TSQ:
        tsq ^= 1u;
        if (mode != M_FM)
            rf_tune();
        break;
    case MI_CLOSE:                                /* this channel becomes the priority channel, or none */
        prio = (prio || mode != M_CH) ? 0 : ch + 1u;
        break;
    case MI_FONT:
        font_i = more ? (font_i + 1 < NFONTS ? font_i + 1 : 0) : (font_i ? font_i - 1 : NFONTS - 1);
        menu_draw();
        return;
    case MI_COLOR:
        theme = more ? (theme + 1 < sizeof themes / sizeof themes[0] ? theme + 1 : 0) : (theme ? theme - 1 : sizeof themes / sizeof themes[0] - 1);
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
    uint32_t ok = tx_band_ok(f) && !(of_i < OF_VFO && (chans[of_i].flags & CH_NOTX));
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
        ln_num(3, chans[of_i].num, 3, '0');
        ln_str(7, chans[of_i].name);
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
        of_put(of_i, of_val ? (uint32_t)(0x8000 + (of_neg ? -(int32_t)of_val : (int32_t)of_val)) : 0x8000u);
        of_close();
    } else if (k == K_HASH) {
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
    bt_rxn=0;bt_rx[0]=0;
    if((R16(GPIOA+IDR)>>14)&1u) return;
    while (*s) {
        if((R16(GPIOA+IDR)>>14)&1u) return;
        put((uint8_t)*s++);
    }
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

static uint32_t at_name(char *out)
{
    return bt_name_parse(bt_rx,out);
}

static uint32_t streq(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* Disconnected-only module configuration. Query/readback must match before
 * reporting success. Never send AT configuration to a connected browser. */
static uint32_t bt_module_rename(const char *wanted)
{
    static const char *const ask[]={"AT+NAME?\r\n","AT+NAME\r\n"};
    char now[16],command[26];
    uint32_t q=2,ok=0,found=0,known=bt_ok>=2u,old_bi=bt_bi;
    if(!bt_name_valid(wanted)) return 1;
    if(!bt_on) return 2;
    if(bt_link || ((R16(GPIOA+IDR)>>14)&1u)) return 3;
    uint32_t cr=R32(0x40013800u),brr=R32(0x4001380Cu),irq=NVIC_ISER&(1u<<27);
    NVIC_ICER=1u<<27;
    R32(0x40013800u)&=~0xA0u;
    u1q_on=0;bt_pins(1);
    for(uint32_t speed=0;speed<(known?1u:10u) && !found;speed++) {
        if(!known) bt_bi=speed;
        u1_speed(bt_brr());
        for(uint32_t i=0;i<2u;i++) {
            at_cmd(ask[i],300);
            if(at_name(now)) {q=i;found=1;break;}
        }
    }
    if(found) {
        ok=streq(now,wanted);
        for(uint32_t style=0;style<3u && !ok;style++) {
            bt_name_command(command,wanted,style);at_cmd(command,300);
            at_cmd(ask[q],300);at_name(now);ok=streq(now,wanted);
        }
        if(ok) {
            R32(GPIOC+BRR)=BT_PWR;delay_ms(300);
            R32(GPIOC+BSRR)=BT_PWR;delay_ms(900);
            at_cmd(ask[q],300);at_name(now);ok=streq(now,wanted);
        }
    }
    if(ok) for(uint32_t i=0;i<16u;i++) {bt_name[i]=now[i];if(!now[i])break;}
    bt_bi=old_bi;bt_pins(0);u1_speed(brr);
    R32(0x40013800u)=cr;
    NVIC_ICPR=1u<<27;if(irq) NVIC_ISER=1u<<27;
    return ok?0:found?5:4;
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
    if (tz_fixed || tz12 < 3u || tz12 > 7u || !g_date[0])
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
    {"VFO+-1", 0, 0, 0}
};
#define NBANDS (sizeof bands / sizeof bands[0])
#define NHITS 8u
static struct { uint32_t f; uint16_t level, seen; } hits[NHITS];
static uint32_t rg_band, rg_f, rg_lo, rg_hi, rg_step, rg_wait, rg_dirty, rg_bins;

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
    if (r >= 78u + sql * 12u) {                    /* as strong as the squelch setting asks for */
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
static uint32_t wp_calc(uint32_t i, uint32_t *brg)
{
    static const uint16_t cosq[10] = { 1024, 1008, 962, 887, 784, 658, 512, 350, 178, 0 };
    int32_t dy = wp[i].lat - g_lati, dx = wp[i].lon - g_loni;
    uint32_t ax, ay, s = 0, r, a, lat = (uint32_t)(g_lati < 0 ? -g_lati : g_lati), d10, c, d;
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
static void spk_start(uint32_t arr, uint32_t mid)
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
}
static void spk_begin(uint32_t arr,uint32_t mid)
{
    spk_start(arr,mid);delay_ms(30);
}

static void boot_note(uint32_t hz, uint32_t ms);
static void msg_chime(void)                        /* new-message sound: two quick rising notes, twice */
{
    static const uint16_t nt[6][2] = { { 1319, 90 }, { 0, 30 }, { 1760, 140 }, { 0, 120 }, { 1319, 90 }, { 1760, 140 } };
    if (is_open)
        squelch(0);
    rf_write(0x30, 0x0000);
    spk_begin(1999u, 1000u);
    tts_dead = 0;
    for (uint32_t i = 0; i < 6u; i++)
        boot_note(nt[i][0], nt[i][1]);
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
static const uint32_t vc_free[4][2] = { { 0x010000u, 0x090000u }, { 0x0EF000u, 0x100000u }, { 0x126000u, 0x130000u }, { 0x167000u, 0x200000u } };

static uint32_t vc_allowed(uint32_t a, uint32_t n)
{
    for (uint32_t i = 0; i < 4; i++)
        if (a >= vc_free[i][0] && a + n <= vc_free[i][1])
            return 1;
    return 0;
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

__attribute__((unused)) static void vc_load(void)
{
    static uint8_t buf[264];
    uint32_t written = 0, frames = 0, r;
    tool_bar("LOAD VOICE");
    hint(6, 60, "Open the voice page on the PC,");
    hint(6, 77, "click Load voice, and wait.");
    hint(6, 94, "Keep the cable plugged in.");
    hint(6, 290, "back: stop");
    R32(GPIOA + 0x24) = (R32(GPIOA + 0x24) & ~(0xFu << 8)) | (1u << 8);    /* PA10: the cable's data in */
    R32(GPIOA + 0x00) = (R32(GPIOA + 0x00) & ~(3u << 20)) | (2u << 20);
    R32(0x40013800u) |= 1u << 2;                                     /* receiver on */
    U_ICR = 0x0Fu;
    for (;;) {
        int32_t c = ser_get(16);
        uint32_t cmd, addr, len, crc, ok = 0, why = 'F';
        if (c < 0) {
            if (scan() == K_BACK)
                break;
            continue;
        }
        if (c != 0x5A || ser_get(50) != 0xA5)
            continue;
        for (len = 0; len < 6; len++) {
            c = ser_get(50);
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
            c = ser_get(50);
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
        if (cmd == 'H') {
            uint32_t id = xf_id();
            put(0x06); put(id >> 16); put(id >> 8); put(id); put(xf_status());
            continue;
        }
        if (cmd == 'Q') {
            put(0x06);
            break;
        }
        if (cmd == 'E') {
            if ((addr & 0xFFFu) || !vc_allowed(addr, 4096u))
                why = 'A';
            else {
                xf_wren();
                xf_cs(1); xf_byte(0x20); xf_byte(addr >> 16); xf_byte(addr >> 8); xf_byte(addr); xf_cs(0);
                ok = xf_wait(600);
                why = 'T';
            }
        } else if (cmd == 'W') {
            if (!len || ((addr & 0xFFu) + len) > 256u || !vc_allowed(addr, len))
                why = 'A';
            else {
                uint8_t back[32];
                xf_wren();
                xf_cs(1); xf_byte(0x02); xf_byte(addr >> 16); xf_byte(addr >> 8); xf_byte(addr);
                for (r = 0; r < len; r++)
                    xf_byte(buf[6 + r]);
                xf_cs(0);
                ok = xf_wait(20);
                why = 'T';
                for (r = 0; ok && r < len; r += 32u) {              /* read back and compare */
                    uint32_t m = len - r < 32u ? len - r : 32u;
                    xf_read(addr + r, back, m);
                    for (uint32_t j = 0; j < m; j++)
                        if (back[j] != buf[6 + r + j]) {
                            ok = 0;
                            why = 'V';
                        }
                }
                if (ok)
                    written += len;
            }
        }
        if (ok) {
            put(0x06);
            if ((++frames & 31u) == 0) {
                ln_clear(21);
                ln_num(0, written >> 10, 5, ' ');
                ln_str(6, "KB written");
                text(&F_MED, 6, 140, ln, C_GREEN, C_BG);
            }
        } else {
            put(0x15);
            put(why);
        }
    }
    R32(GPIOA + 0x00) &= ~(3u << 20);                               /* PA10 back to the talk button */
    vc_check();
    ln_clear(21);
    ln_str(0, vc_n ? "Voice ready:" : "No voice loaded");
    if (vc_n)
        ln_num(13, vc_n, 4, ' ');
    text(&F_MED, 6, 180, ln, vc_n ? C_GREEN : C_RED, C_BG);
    hint(6, 210, "Press a key.");
    while (scan() != K_NONE)
        delay_ms(16);
    while (scan() == K_NONE)
        delay_ms(16);
    while (scan() != K_NONE)
        delay_ms(16);
}

/* ---- TEXT: short messages between radios with the radio chip's own data modem ----------------------
   Made to work with the TEXT app of the user's AR-5RM kit (firmware-source/apps/textapp/src/logic.rs):
   the same modem registers (450 baud direct FM, 4-byte sync 30 72 57 6C), the same 32-byte packet
   (B5, sender, message number, part<<4 | parts, 25 characters, checksum from 0x5A, 55 55; all XORed
   with the same fixed sequence), and the same call and response: a message is repeated until the
   other radio confirms it, up to eight tries. Messages are kept only until the radio is switched off. */
#define T_CHARS 25u
#define T_MAX 50u
#define T_LOG 5u
#define T_F (*font_sets[font_i][2])
enum { TS_NONE, TS_GOT, TS_SENDING, TS_OK, TS_FAIL };
static struct { uint8_t st, len; char t[T_MAX]; } tlog[T_LOG];
static uint8_t t_comp[T_MAX], t_out[T_MAX], t_rx[32], t_join[T_MAX];
static uint16_t t_saved[10];
static const uint8_t t_regs[10] = { 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x70, 0x72, 0x2B };
__attribute__((unused)) static uint32_t t9_off;
static uint32_t t9_n, t9_pick, t9_start;   /* word prediction is on unless t9_off */
#define t9_on 0                               /* word prediction removed (owner's request) */
static uint32_t t_clen, t_tapkey, t_tapi, t_tapleft, t_now, t_me, t_nextid, t_outlen, t_outid, t_pending, t_tries,
    t_retry_at, t_lastbusy, t_reply_due, t_reply_at, t_reply_to, t_reply_id, t_rxact, t_rxi, t_join_act,
    t_join_from, t_join_id, t_join_total, t_join_have, t_join_at, t_has_last, t_last_from, t_last_id, t_outslot,
    t_can_tx, t_pings, t_note_left, t_armed, t_self, t_ntx, t_ndone, t_nsync, t_nok, t_nbad, t_say_due, t_say_slot;
#define tx_plain tx_plain_
static const char *t_note;
static const char t_taps[10][8] = { " 0", ".,?!-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };

/* Messages, iPhone style: received in grey on the left, sent in blue on the right, "Delivered" under the
   newest one sent, "Not Delivered" in red under any that failed. Newest at the bottom. */
#define TX_RECV C_TILE
#define TX_WAIT C_GROUP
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
            text(&T_F, x + 8u, (uint32_t)y + 5u + row * 17u, ln, bg==C_BLUE?C_ONBAR:C_TEXT, bg);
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
        text(&F_S8, 22, 264, "Text Message", C_DIM, C_BG);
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
        lcd_rect(219u - i, 265u + i, 2u * i + 1u, 1, C_ONBAR);
    lcd_rect(218, 270, 3, 11, C_ONBAR);
}

static void t_frame(void)                          /* header: back, the round picture with initials, the name */
{
    uint32_t c = mode == M_CH ? ch + 1u : chan_at(freq), k = 0, r, mhz;
    const char *nm = c ? chans[c - 1u].name : "VFO";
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
    text(&F_S8, ini[1] ? 112u : 116u, 32, ini, C_ONBAR, 0x6B6Du);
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
    text_c(&F_S8, 300, "OK:send #:del P1:clr P2:read", C_DIM, C_BG);
}

static void nb_show(uint32_t slot)                 /* an iPhone-style banner on home for a new message */
{
    uint32_t n = tlog[slot].len, i;
    rcard(6, 4, 228, 64, C_TILE);
    rbox(14, 12, 26, 26, C_PURP);
    draw_icon(13, 15, 13, C_ONBAR, C_PURP);
    text(&F_S8, 48, 16, "MESSAGES", C_DIM, C_TILE);
    text(&F_S8, 202, 16, "now", C_DIM, C_TILE);
    ln_clear(26);
    for (i = 0; i < 24u && i < n; i++)
        ln[i] = tlog[slot].t[i];
    if (n > 24u)
        ln[21] = ln[22] = ln[23] = '.';
    ln[i] = 0;
    text(&F_S8, 14, 44, ln, C_TEXT, C_TILE);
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

static uint32_t t_store(const uint8_t *s, uint32_t n, uint32_t st)
{
    uint32_t i;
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
    t_common(34);
    rf_write(0x5E, (64u << 3) | 1u);
    rf_write(0x3F, 0x3002);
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
    if (!tx_start()) { t_self = 0; tx_plain = 0; return 0; }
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
            t_rxact = 1;
            t_rxi = 0;
            wait = 350;
        }
        if ((flags & 0x1000u) && t_rxact) {
            t_word();
            wait = 350;
        }
        if ((flags & 0x2000u) && t_rxact)
            while (t_rxi < 32u)
                t_word();
        else if (flags & 0x2000u)
            t_rx_restart();
        if (t_rxact && t_rxi >= 32u) {
            t_rxact = 0;
            R32(GPIOC + BSRR) = LAMP;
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
    if ((rf_read(0x67) & 0x1FFu) >= 78u + sql * 12u)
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
    t_can_tx = signalling_ok() && tx_freq() == freq;       /* simplex only, and only where the radio may transmit */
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
    t_can_tx = signalling_ok() && tx_freq() == freq;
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
        puts_(chans[ch].name);
    else if ((c = chan_at(freq)) != 0)
        puts_(chans[c - 1u].name);
    else
        puts_("VFO");
    put(';');
    bt_dec(mode == M_FM ? fm_level() : s_level());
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
    put(';');bt_dec(zone);
    put(';');bt_dec(mode==M_CH?zone_position(ch):0);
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

#if AU_POCSAG_RX
static void poc_bt_status(void);
static void poc_bt_history(uint32_t cursor);
static uint32_t poc_configure(const char *s,uint32_t len);
static void poc_bt_config(void);
#endif

static uint32_t ap_pack(const char *c);
#include "bt_identity.h"
static void bt_cmd(void)
{
    char c = btl[0];
    uint32_t sane = c == '?' || c == 'D' || c == 'L' || c == 'Q' || c == 'V' || c == 'I' || c == 'Z' || c == 'J' || c == 'P' || c == 'S' || c == 'N' || c == 'F' || c == 'T' || c == 'K' || c == 'G' || c == 'C' || c == 'U';
    for (uint32_t i = 1; i < btl_n && sane; i++)
        sane = btl[i] >= 0x20 && btl[i] < 0x7F;
    if (!sane) {                                   /* junk: the speed may be wrong */
        bt_bad++;
        return;
    }
    bt_good++;
    if (bt_ok < 2u) {                              /* two sensible lines at one speed settle it */
        bt_wait = 0;
        if (++bt_ok == 2u && in_menu == SCR_MENU && bt_sub)
            bt_page_draw();
    }
    if (c == '?')
        bt_line('#', "UV32 fw 6.10.1", 99);
    else if(c=='D') {
        static const uint8_t regs[]={0,0x10,0x30,0x7E,0x48};
        put('d');for(uint32_t i=0;i<sizeof regs;i++){put(';');put_hex(rf_read_up(regs[i]),4);}
        put(';');bt_dec(cp4819);put(';');bt_dec(rf_repairs);put(';');bt_dec(aud_lv);put(';');bt_dec(sq_classic);eol();
    }
    else if(c=='L') {
        if(btl_n!=2u||btl[1]<'0'||btl[1]>'2'||txing||ptt){bt_line('E',"RR",2);return;}
        aud_lv=(uint8_t)(btl[1]-'0');
        if(!poc_active){t_bg_stop();if(mode!=M_FM)rf_tune();set_save();}
        bt_line('O',"K",1);
    }
    else if(c=='Q') {
#if AU_POCSAG_RX
        if(btl_n>1u) {
            if(txing||ptt||!poc_configure(btl+1,btl_n-1u)){bt_line('E',"RR",2);return;}
            bt_line('O',"K",1);
        }
        poc_bt_config();
#else
        bt_line('E',"RR",2);
#endif
    }
    else if(c=='V') {
        if(btl_n>1u) {
            if(txing||ptt||!mic_gain_set(btl+1,btl_n-1u)){bt_line('E',"RR",2);return;}
            bt_line('O',"K",1);
        }
        puts_("v;");bt_dec(mic_gain);eol();
    }
    else if(c=='I') {
        if(txing||ptt||!bt_identity(btl+1,btl_n-1u)){bt_line('E',"RR",2);return;}
        if(!poc_active)set_save();
        bt_line('O',"K",1);
    }
    else if(c=='Z') {
        uint32_t n=0,i=1,valid=1;
        for(;i<btl_n;i++) {
            if(btl[i]<'0'||btl[i]>'9'||i>2u) {valid=0;break;}
            n=n*10u+(uint32_t)(btl[i]-'0');
        }
        if(btl_n>1u) {
            if(!valid||n>26u) {bt_line('E',"RR",2);return;}
            tz12=n;tz_fixed=1;
            if(!poc_active&&!txing&&!ptt) set_save();
            status_clock();
            if(in_menu==SCR_MENU)menu_draw();
            bt_line('O',"K",1);
        }
        puts_("z;");bt_dec(tz12);eol();
    }
    else if (c == 'S')
        bt_status();
#if AU_POCSAG_RX
    else if (c == 'P')
        poc_bt_status();
    else if (c == 'J')
        poc_bt_history(bt_num(1));
#endif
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
        if (n < NCHAN && chans[n].f)
            bt_go_home();
        if (in_menu == SCR_HOME && n < NCHAN && chans[n].f) {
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
            if (!chans[n].f)
                continue;
            puts_("c;");                           /* c;index;number;hz;name;flags */
            bt_dec(n);
            put(';');
            bt_dec(chans[n].num);
            put(';');
            bt_dec(chans[n].f * 10u);
            put(';');
            for (uint32_t j = 0; j < sizeof chans[n].name && chans[n].name[j]; j++)
                put((uint8_t)chans[n].name[j]);
            put(';');
            bt_dec(chans[n].flags);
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
            bt_line('#', "UV32 fw 6.10.1 Bluetooth", 99);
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
            if (in_menu == SCR_MENU && bt_sub)
                bt_page_draw();
        } else if (bt_bad >= 6u && !bt_good) {     /* settled, yet only junk comes in: look again */
            bt_ok = 0;
            if (in_menu == SCR_MENU && bt_sub)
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
    if (!signalling_ok())
        return;
    if (dt_n == 19u)
        dt_n = 0;
    dt_sent[dt_n++] = k == K_STAR ? '*' : k == K_HASH ? '#' : (char)('0' + d);
    dt_draw();
    if (!tx_start()) return;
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
typedef struct { char name[8]; uint32_t down; } Sat;
#define SAT_PASSES 120u
typedef struct { uint32_t magic, made, npass, nsat; Sat s[8]; Pass p[SAT_PASSES]; } SatTab;
static const SatTab sattab_ = { 0x50544153u, 0, 0, 0, { { "", 0 } }, { { 0, 0, 0, 0, { 0 }, { 0 }, { 0 }, 0 } } };
static const SatTab *sattab(void)
{
    const SatTab *p = &sattab_;
    __asm__ volatile("" : "+r"(p));
    return p;
}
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
    const SatTab *T = sattab();
    uint32_t now = utc_now(), row = 0, n = T->npass > SAT_PASSES ? SAT_PASSES : T->npass;
    gps_new = 0;
    ln_clear(21);
    if (!n)
        ln_str(0, "No passes loaded");
    else if (!now)
        ln_str(0, "Waiting for GPS time");
    else
        ln_str(0, "Next passes");
    text(&F_MED, 6, 34, ln, now && n ? C_GREEN : C_FREQ, C_BG);
    for (st_first = 0; now && st_first < n && T->p[st_first].t + T->p[st_first].dur < now; st_first++)
        ;
    for (uint32_t i = st_first; row < 7u; i++, row++) {
        uint32_t sel = row == st_sel, bg = sel ? C_ACCENT : C_BG, fg = sel ? 0x0000u : C_TEXT;
        ln_clear(21);
        if (now && i < n && T->p[i].sat < 8u) {
            const Pass *p = &T->p[i];
            ln_str(0, T->s[p->sat].name);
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
        ln_str(0, "All past: reload page");
        text(&F_MED, 6, 62, ln, C_RED, C_BG);
    }
}

static int32_t st_lerp(int32_t a, int32_t b, uint32_t fr)
{
    return a + (((b - a) * (int32_t)fr) >> 8);
}

/* The chosen pass: where to point, how long, and the receive frequency with its Doppler shift. */
static void st_follow(void)
{
    const SatTab *T = sattab();
    const Pass *p = &T->p[st_pass];
    uint32_t now = utc_now(), x = 0, seg, fr, r, k, f, az, el;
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
    k = udiv(T->s[p->sat].down, 49965, &r);
    f = rr >= 0 ? T->s[p->sat].down - udiv((uint32_t)rr * k, 10000, &r) : T->s[p->sat].down + udiv((uint32_t)(-rr) * k, 10000, &r);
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
    k = freq > T->s[p->sat].down ? freq - T->s[p->sat].down : T->s[p->sat].down - freq;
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
    st_track = st_sel = 0;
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
    const SatTab *T = sattab();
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
    } else if (k == K_OK && utc_now() && st_first + st_sel < T->npass && st_first + st_sel < SAT_PASSES) {
        st_pass = st_first + st_sel;
        st_track = 1;
        st_last = 0;
        scanning = 0;
        set_mode(M_VFO);
        in_menu = SCR_SAT;
        tool_bar("SATELLITES");
        ln_clear(21);
        ln_str(0, T->s[T->p[st_pass].sat].name);
        text(&F_MED, 6, 34, ln, C_ACCENT, C_BG);
        hint(6, 284, "Listen only. Tunes itself.");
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
    freq = 14517500u;
    mode = M_VFO;
    if (!tx_ok()) {
        freq = save_f; mode = save_m;
        return 0;
    }
    tx_plain_ = 1;
    if (!tx_start()) { tx_plain_ = 0; freq = save_f; mode = save_m; return 0; }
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
    freq_line(14517500u, 160, C_CYAN);
    if (ap_edit) {
        hint(6, 250, "Keys type, * deletes");
        hint(6, 267, "OK: save   back: cancel");
    } else {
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
    else if (k == K_HASH) {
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

#include "zones_app.h"

/* ---- app launcher: two pages of tiles ------------------------------------------------------------- */
static uint32_t app_i;
#include "icons.h"
static const struct { char name[8]; uint16_t color; } apps[] = {           /* label, icon colour; blank entries reserve removed app IDs */
    {"RADIO", C_BLUE}, {"SCOPE", C_GREEN}, {"HUNT", C_ORNG}, {"SCAN", C_RED}, {"SONDE", C_CYAN}, {"DUAL", C_ORNG},
    {"FM", C_BLUE}, {"GPS", C_BLUE}, {"SETUP", C_DIM}, {"RANGE", C_PURP}, {"ZONES", C_CYAN}, {"WAYPT", C_GREEN},
    {"", C_BG}, {"TEXT", C_PURP}, {"", C_BG}, {"DTMF", C_GREEN}, {"", C_BG},
    {"SAT", C_ORNG}, {"APRS", C_GREEN}, {"COMPASS", C_RED}, {"SMETER", C_YEL}
#if AU_POCSAG_RX
    , {"POCSAG", C_PURP}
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
#if AU_POCSAG_RX
#define NG 14u
static const uint8_t order[NG] = { 10, 2, 3, 18, 17, 6, 5, 19, 20, 21, 1, 9, 11, 15 };
#else
#define NG 13u
static const uint8_t order[NG] = { 10, 2, 3, 18, 17, 6, 5, 19, 20, 1, 9, 11, 15 };
#endif
static const uint8_t dock[4] = { 0, 13, 7, 8 };
static uint32_t app_pg;
static uint32_t app_page(uint32_t i)
{
    uint32_t r;
    return i >= NG ? app_pg : udiv(i, APG, &r);
}
static uint32_t app_of(uint32_t i)
{
    return i >= NG ? dock[i - NG] : order[i];
}
static uint32_t bg_at(uint32_t y)
{
    return y >= 280u ? C_GROUP : y >= 22u && y < 107u ? C_WALL : C_BG;
}
static void draw_icon36(uint32_t i, uint32_t x, uint32_t y, uint32_t fg)
{
    if(i==10u) {
        for(uint32_t r=0;r<3u;r++) {
            lcd_rect(x+5u,y+6u+r*9u,5u,5u,fg);
            lcd_rect(x+13u,y+7u+r*9u,18u,3u,fg);
        }
        return;
    }
#if AU_POCSAG_RX
    if(i==21u) { /* pager outline, display and two buttons */
        lcd_rect(x+5u,y+7u,26u,22u,fg);
        lcd_rect(x+8u,y+10u,20u,11u,C_PURP);
        lcd_rect(x+10u,y+13u,16u,2u,fg);
        lcd_rect(x+12u,y+24u,3u,2u,C_PURP);
        lcd_rect(x+21u,y+24u,3u,2u,C_PURP);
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
        draw_icon(a, x + 4u, y + 4u, C_ONBAR, apps[a].color);
    else {
        draw_icon36(a, x + 11u, y + 11u, C_ONBAR);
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
#if AU_POCSAG_RX
    if(i==21u) { poc_open(); return; }
#endif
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
    case 10: zones_open(); break;
    case 11: wp_open(); break;
    case 13: t_open(); break;
    case 15: dt_open(); break;
    case 17: st_open(); break;
    case 18: ap_open(); break;
    case 19: gps_open(); gps_show(1); break;      /* compass: the GPS app's compass view */
    case 20: sm_open(); break;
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
    } else if (k == K_UP) {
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

#include "bt_name_setup.h"

static void bt_sub_key(uint32_t k)
{
    if(bt_editing) {bt_name_editor_key(k);return;}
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
        } else if (bt_si == 2u) {
            bt_name_editor_open();
        } else if (bt_si == 3u) {                  /* the live check of the chip */
            bt_check();
            bt_page_draw();
        }
    }
}

#if AU_POCSAG_RX
#include "pocsag_app.h"
#endif

static void on_key(uint32_t k)
{
#if AU_POCSAG_RX
    if (poc_active) { poc_key(k); return; }
#endif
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
        if (in_menu == SCR_ZONES) zones_key(k);
        else if (in_menu == SCR_RANGE) rg_key(k);
        else if (in_menu == SCR_WPT) wp_key(k);
        else if (in_menu == SCR_DTMF) dt_key(k);
        else if (in_menu == SCR_SAT) st_key(k);
        else if (in_menu == SCR_APRS) ap_key(k);
        else if (in_menu == SCR_TEXT) t_key(k);
        else if (in_menu == SCR_SMTR) tool_key(k, K_BACK, K_OK, K_UP, K_DOWN, K_P1, K_P2);
        else if (in_menu == SCR_OFFS) of_key(k);
        else if (k == K_BACK) tool_close();       /* any screen without keys of its own: back still leaves */
        return;
    }
    if (in_menu > SCR_MENU) {
        tool_key(k, K_BACK, K_OK, K_UP, K_DOWN, K_P1, K_P2);
        return;
    }
    if (in_menu) {
        if (bt_sub) {
            bt_sub_key(k);
            return;
        }
        if (k == K_UP || k == K_DOWN)
            menu_move(k == K_DOWN);
        else if (k == K_OK || k == K_P2)
            menu_change(1);
        else if (k == K_P1)
            menu_change(0);
        else if (k == K_BACK) {set_commit();home_draw();}
        return;
    }
    if (k == K_OK) {
        apps_open();
        return;
    }
    if (scanning && k != K_HASH) {                /* any key stops a scan */
        scanning = 0;
        draw_status();
    }
    if (k < 20u && digit_of[k] != 0xFFu) {
        uint32_t want = mode == M_FM ? 4u : mode == M_CH ? 3u : 6u;   /* channels: a 3-digit channel number */
        entry = entry * 10u + digit_of[k];
        nentry++;
        if (nentry == 1)
            draw_name();
        if (nentry == want) {
            uint32_t e = entry;
            entry = nentry = 0;
            if (mode == M_FM) {
                if (e >= 875u && e <= 1080u)
                    fm = e;
            } else if (mode == M_CH) {
                uint32_t i=zone_index(e);
                if(i<NCHAN) ch=i;
                draw_status();
            } else if (e >= 100000u && e < 600000u) {
                uint32_t c = chan_at(e * 100u);
                freq = e * 100u;
                if (c) {                          /* a saved channel there (462.562 finds 462.5625): go to it */
                    ch = c - 1u;
                    mode = M_CH;
                    if(zone && !zone_has(ch)) zone=channel_zone(ch);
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
    return other.mode == M_CH ? chans[other.ch].f : other.freq;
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
    rf_audio(0);
}
static void fm_watch(void)
{
    if (fmw_off)
        return;
    rssi = rf_read(0x67) & 0x1FFu;
    uint32_t seen=sq_seen(rssi);
    fmw_hi=seen?fmw_hi+1u:0;
    fmw_lo=(!seen&&(sq_classic?rssi+8u<78u+sql*12u:1u))?fmw_lo+1u:0;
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
    uint32_t th=78u+sql*12u,want;
    if (dw_phase) {                                /* dual watch: a short look at the other side */
        uint32_t r = rf_read(0x67) & 0x1FFu;
        dw_hit = sq_seen(r) ? dw_hit + 1 : 0;
        if (dw_hit >= (sq_classic?2u:5u)) {                        /* a signal there: that side becomes the one in use */
            ab_switch();
            dw_hold = 150;
        } else if (++dw_cnt >= (sq_classic?4u:6u)) {
            dw_phase = 0;
            rf_hop(freq);
            hi = lo = 0;
        }
        return;
    }
    uint32_t need = tsq && cur_tone() && !mon, found = !need || (rf_read(0x0C) & 0x0400u);
    rssi = rf_read(0x67) & 0x1FFu;
    uint32_t seen=sq_seen(rssi);
    hi=seen&&found?hi+1u:0;
    lo=(!seen&&(sq_classic?rssi+8u<th:1u))?lo+1u:0;
    tone_lost = found ? 0 : tone_lost + 1u;
    want = is_open;
    if (mon || (sql == 0 && !need))
        want = 1;
    else if (need && is_open && tone_lost >= 15u)  /* carrier still there but the tone has gone */
        want = 0;
    else if (hi >= (sq_classic?2u:5u))
        want = 1;
    else if (lo >= (scanning?6u:15u) || (scanning && !is_open))
        want = hi >= (sq_classic?2u:5u);
    if (text_hush) {
        text_hush--;
        want = 0;
    }
    if (want != is_open) {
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
    if (is_open && !mon && ++at_tick >= 8u) {      /* auto tone: what the repeater sends */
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
        } else if (prio && mode == M_CH && prio <= NCHAN && zone_has(prio - 1u) && ch != prio - 1u && (++scan_n & 3u) == 0) {
            scan_back = ch + 1u;
            ch = prio - 1u;
            retune();
            draw_status();
        } else
            move(1);
        scan_wait = 3;
    }
}


/* ---- boot logo and jingle (designed with ChatGPT: "WAVEX") ------------------------------------------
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
    lcd_clear();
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
    text(&F_MED, 60, 268, "UV-32 RADIO", C_DIM, C_BG);
    lcd_rect(82, 302, 76, 3, C_CYAN);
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
    uint32_t last = K_NONE, stable = 0, tick = 0, r30, hash_hold = 0;

    SYST_CSR = 0;
    SYST_RVR = 96000u - 1u;
    SYST_CVR = 0;
    SYST_CSR = 5;
    pins_init();
    make_input_pullup(GPIOC, 8);
    make_input_pullup(GPIOC, 9);
    R32(GPIOA + BSRR) = FM_SEL;
    make_output(GPIOA, 13);
    R32(GPIOF + BSRR) = FM_SDA | FM_SCL;
    make_output(GPIOF, 4);
    make_output(GPIOF, 5);
    say("uv32 fw 6.8");
    lcd_init();
    lcd_clear();
    boot_show();                                  /* stays up until the home screen is drawn */
#if AU_POCSAG_RX
    poc_frequency=14858750u;
#endif
    mic_gain=18u;
    sql = 2;
    step_i = 2;
    fm = 949;
    mode = M_CH;
    ch = 0; /* AU defaults start on CB01, not US NOAA weather. */
    freq = chans[ch].f;
    other.mode = M_VFO;                           /* side B starts as a VFO on 146.520 */
    other.freq = 14652000u;
    tz12 = 4;                                     /* UTC-8 until set otherwise */
    set_load();                                   /* then whatever was saved last time */
    wp_load();
    batt_init();
    batt_read();
    rf_start();
    rf_tune();
    r30 = rf_read(0x30);
    boot_play();
    /* The memory chip is left alone (owner's request after 2.7/2.8 were slow): no voice from it, no backup, no loading. */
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
#if AU_POCSAG_RX
        if (poc_active) poc_poll();
#endif

        knob_poll();
        tick_seed += 1u + (R16(GPIOC + IDR) & 1u);
        if (knob_turned && bl_dark) {             /* in the dark the knob only brings the light back */
            bl_wake();
            knob_turned = 0;
        }
        if (knob_turned && !txing && !ptt) {
            int32_t n = knob_turned;
            bl_idle = 0;
            knob_turned = 0;
            if (in_menu == SCR_GPS || in_menu == SCR_RANGE || in_menu == SCR_TEXT || (in_menu == SCR_SAT && st_track))
                ;
            else if (in_menu == SCR_APPS)
                on_key(n > 0 ? K_P2 : K_P1);
            else if (in_menu == SCR_ZONES) {
                for(;n>0;n--) zones_key(K_DOWN);
                for(;n<0;n++) zones_key(K_UP);
            } else if (in_menu > SCR_MENU)
                on_key(n > 0 ? K_UP : K_DOWN);
            else if (in_menu) {
                for (; n > 0; n--)
                    menu_move(1);
                for (; n < 0; n++)
                    menu_move(0);
            } else if(mode!=M_FM) {
                for(;n>0;n--) zone_rotate(1);
                for(;n<0;n++) zone_rotate(0);
                entry=nentry=0;
                if(mode!=M_CH) {set_mode(M_CH);before_fm=M_CH;} else retune();
                draw_status();
            } else {
                scanning = 0;
                for (; n > 1; n--)
                    bump(1);
                for (; n < -1; n++)
                    bump(0);
                move(n > 0);
            }
        }

        if ((tick & 7u) == 0) {                   /* keys every 16 ms */
            /* The talk button shares its pin with the cable's data line, so it must read low for
               three looks in a row (48 ms) before it counts. */
            uint32_t p;
            ptt_low = (R16(GPIOA + IDR) & (1u << 10)) ? 0 : ptt_low + 1;
            p = ptt_low >= 3u;
            if (p != ptt) {
                ptt = p;
                bl_wake();
                if (p && in_menu && in_menu != SCR_SAT && !poc_active)
                    tool_close();
                if (p && in_menu != SCR_SAT && tx_ok()) {     /* the satellite screen is listen only */
                    tx_spent = 0;
                    tx_start();
                } else if (!p) {
                    if (txing)
                        tx_stop();
                    tx_spent = 0;
                }
                draw_name();
                draw_rx();
            }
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
            } else {
                static const uint16_t bl_lim[4] = { 1875, 3750, 0, 937 };      /* in key scans of 16 ms */
                bl_swallow = 0;
                if (bl_lim[bl_i] && !bl_dark && in_menu != SCR_SPEC && in_menu != SCR_HUNT && in_menu != SCR_RANGE && in_menu != SCR_SMTR
                    && in_menu != SCR_GPS && in_menu != SCR_WPT && in_menu != SCR_SAT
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
                if (hash_hold && last == K_HASH)    /* a short press of #: scan, as before */
                    on_key(K_HASH);
                hash_hold = 0;
                last = k;
                stable = 0;
            }
            if (k == K_HASH && stable == 2u && in_menu == SCR_HOME && mode != M_FM && !nentry && !nb_left)
                hash_hold = 1;                    /* wait: held, it opens the offset screen */
            else if (k != K_NONE && k != K_MULTI && (stable == 2u || (stable >= 30u && (k == K_UP || k == K_DOWN) && !(stable & 3u))))
                on_key(k);
            if (hash_hold && stable >= 45u) {     /* # held 0.7 s: type the repeater offset */
                hash_hold = 0;
                of_open();
            }
        }

        if (gps_on) {
            gps_poll();
            if (gps_new && (tick & 127u) == 0) {
                if (in_menu == SCR_GPS)
                    gps_draw();
                else if (in_menu == SCR_WPT)
                    wp_draw();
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
        if((tick & 511u)==0) status_clock();
        bt_tick();
        if (nb_left && !--nb_left && in_menu == SCR_HOME)
            home_draw();                           /* the message banner has had its time */
        if (poc_active) {
            /* Dedicated FIFO RX owns the modem until Back. */
        } else if (in_menu == SCR_TEXT) {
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
            if (in_menu == SCR_HOME && !scanning && !dual && !ptt) {
                if (!t_armed)                      /* texts heard on home too: modem on the current frequency */
                    t_bg_arm();
                t_poll();
            } else
                t_bg_stop();
            if (++sub >= 10u) {
                sub = 0;
                static uint32_t health;
                if(++health>=25u){
                    health=0;
                    if(!ptt&&rf_read(0x10)!=(cp4819?0x007Au:0x0318u)){
                        t_bg_stop();rf_start();rf_tune();rf_repairs++;
                    }
                }
                listen();
                if (in_menu == SCR_HUNT)
                    hunt_update();
                else if (in_menu == SCR_SMTR)
                    sm_update();
            }
        } else if (!txing) {                       /* FM broadcast: keep an ear on the other side */
            static uint32_t fsub;
            if (++fsub >= 10u) {
                fsub = 0;
                fm_watch();
                draw_meter(0);
            }
        }

        if ((tick & 2047u) == 0 && !txing) {      /* battery about every four seconds */
            uint32_t was = batt_bar();
            batt_read();
            if (batt_bar() != was)
                draw_status();
        }
        if ((tick & 255u) == 0) {
            draw_meter_text();
            if (bt_link)                           /* the computer's live view: about twice a second */
                bt_status();
            if ((tick & 511u) == 0) {
                up_s++;
                ap_tick();
                if (!txing && !ptt && !poc_active && in_menu != SCR_SPEC && in_menu != SCR_RANGE && in_menu != SCR_TEXT)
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
