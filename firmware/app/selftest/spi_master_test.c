// SPDX-License-Identifier: MIT
// SPI3 master loopback test: plays the Pi against the SPI2 slave.
// Jumpers: PC10->PB13 (SCK), PC12->PB15 (MOSI), PB14->PC11 (MISO), PB1->PB12 (NSS).
// Built only with -DSPI_SELFTEST=ON.
// Scenario: PING (FRESH) -> HELLO -> respond while NSS low -> replay cache
//           -> ISR worst case -> PING loop.

#include "spi_master_test.h"
#include "drivers/spi_slave.h"
#include "proto/cmd_core.h"
#include "proto/commands.h"
#include "proto/cmd_irq.h"
#include "kestrel/task.h"
#include "merlin/frame.h"
#include "merlin/status.h"
#include "stm32f3xx.h"
#include "uart.h"
#include <stdint.h>

#define CS_PIN         1U
#define SPI3_FIRST_PIN 10U
#define SPI3_LAST_PIN  12U
#define SPI3_AF        6U
#define BIG_LEN        200U                 /* big PING payload for ISR timing */
#define READ_LEN       (12U + BIG_LEN + 4U) /* fits the echo of BIG_LEN */
#define PRINT_LEN      24U                  /* print only the first bytes */
#define T_RECOVER_MS   2U   /* gap after a write: EXTI re-arm + proto_task answer */
#define NSS_HOLD_MS    5U   /* hold NSS low so the EC answers mid-transaction */
#define CORE_MHZ       72U
#define CORRUPT_CRC    0    /* 1: flip last CRC byte of every request, expect BAD_CRC */

static uint8_t tx_req[MEC_FRAME_MAX_LEN];
static uint8_t rx_resp[READ_LEN];
static mec_frame_t resp;
static uint8_t next_seq = 1;
static uint8_t last_seq;
static uint8_t big[BIG_LEN];

/* ---- low level ---------------------------------------------------------- */

static uint8_t xfer(uint8_t tx)
{
    while (!(SPI3->SR & SPI_SR_TXE)) {
    }
    *(volatile uint8_t *)&SPI3->DR = tx;
    while (!(SPI3->SR & SPI_SR_RXNE)) {
    }
    return *(volatile uint8_t *)&SPI3->DR;
}

static void cs_low(void) { GPIOB->BRR = (1U << CS_PIN); }

static void cs_high(void)
{
    while (SPI3->SR & SPI_SR_BSY) {
    }
    GPIOB->BSRR = (1U << CS_PIN);
}

/* ---- printing ----------------------------------------------------------- */

static void put_str(const char *s)
{
    while (*s) {
        uart_putc(*s++);
    }
}

static void put_hex(uint8_t b)
{
    static const char hex[] = "0123456789abcdef";
    uart_putc(hex[b >> 4]);
    uart_putc(hex[b & 0x0F]);
}

static void put_hex16(uint16_t v)
{
    put_hex((uint8_t)(v >> 8));
    put_hex((uint8_t)v);
}

static void put_field(const char *name, uint8_t v)
{
    put_str(name);
    put_hex(v);
    uart_putc(' ');
}

static const char *status_name(uint8_t s)
{
    switch (s) {
    case MEC_STATUS_OK:              return "OK";
    case MEC_STATUS_IN_PROGRESS:     return "IN_PROGRESS";
    case MEC_STATUS_NO_REQUEST:      return "NO_REQUEST";
    case MEC_STATUS_BAD_CRC:         return "BAD_CRC";
    case MEC_STATUS_BAD_FRAME:       return "BAD_FRAME";
    case MEC_STATUS_INVALID_COMMAND: return "INVALID_COMMAND";
    case MEC_STATUS_INVALID_LENGTH:  return "INVALID_LENGTH";
    case MEC_STATUS_NOT_PERMITTED:   return "NOT_PERMITTED";
    default:                         return "?";
    }
}

/* ---- transactions ------------------------------------------------------- */

/* Write transaction with an explicit seq. */
static void send_req_seq(uint8_t cmd, uint8_t seq, const uint8_t *payload, uint16_t len)
{
    mec_frame_t f = {0};
    f.sof = MEC_FRAME_SOF_REQ;
    f.cmd = cmd;
    f.seq = seq;
    f.len = len;
    for (uint16_t i = 0; i < len; i++) {
        f.payload[i] = payload[i];
    }
    last_seq = f.seq;

    int n = mec_frame_encode(&f, tx_req, sizeof(tx_req));
    if (n < 0) {
        put_str("encode failed\r\n");
        return;
    }
#if CORRUPT_CRC
    tx_req[n - 1] ^= 0xFFU;
#endif

    cs_low();
    for (int i = 0; i < n; i++) {
        (void)xfer(tx_req[i]);
    }
    cs_high();
}

/* Write transaction with a fresh seq. */
static void send_req(uint8_t cmd, const uint8_t *payload, uint16_t len)
{
    send_req_seq(cmd, next_seq++, payload, len);
}

/* Read transaction; hold_ms keeps NSS low before clocking (0 = normal). */
static void read_and_print(const char *label, uint32_t hold_ms)
{
    cs_low();
    if (hold_ms) {
        kestrel_delay(hold_ms); /* EC answers while NSS is low -> deferred */
    }
    for (uint16_t i = 0; i < READ_LEN; i++) {
        rx_resp[i] = xfer(0x00);
    }
    cs_high();

    /* line 1: decoded header */
    put_str(label);
    put_str(" -> ");
    int r = mec_frame_decode(rx_resp, READ_LEN, MEC_FRAME_SOF_RESP, &resp);
    if (r != MEC_FRAME_OK) {
        put_str("DECODE ERROR ");
        put_hex((uint8_t)(-r));
    } else {
        put_field("cmd=", resp.cmd);
        put_field("seq=", resp.seq);
        put_str("status=");
        put_str(status_name(resp.status));
        put_str(" flags=");
        put_hex(resp.flags);
        if (resp.flags & MEC_FLAG_FRESH) {
            put_str("(FRESH)");
        }
        if (resp.flags & MEC_FLAG_EVT) {
            put_str("(EVT)");
        }
        if (resp.flags & MEC_FLAG_CACHED) {
            put_str("(CACHED)");
        }
        put_str(" len=");
        put_hex16(resp.len);
        put_str(" crc=ok");
        if (resp.seq != last_seq) {
            put_str("  !! seq mismatch, sent ");
            put_hex(last_seq);
        }
    }
    put_str("\r\n");

    /* line 2: payload (first PRINT_LEN bytes) */
    if (r == MEC_FRAME_OK && resp.len > 0) {
        put_str("   payload: ");
        uint16_t n = (resp.len < PRINT_LEN) ? resp.len : PRINT_LEN;
        for (uint16_t i = 0; i < n; i++) {
            put_hex(resp.payload[i]);
            uart_putc(' ');
        }
        if (resp.len > PRINT_LEN) {
            put_str("...");
        }
        put_str("\r\n");
    }

    /* line 3: raw MISO bytes (first PRINT_LEN) + counters */
    put_str("   raw:     ");
    for (uint8_t i = 0; i < PRINT_LEN; i++) {
        put_hex(rx_resp[i]);
        uart_putc(' ');
    }
    put_str(" ok=");
    put_hex((uint8_t)spi_slave_req_ok());
    put_str(" hits=");
    put_hex((uint8_t)spi_slave_replay_hits());
    put_str("\r\n");
}

/* One normal command: write, wait T_RECOVER, read. */
static void transact(const char *label, uint8_t cmd, const uint8_t *payload, uint16_t len)
{
    send_req(cmd, payload, len);
    kestrel_delay(T_RECOVER_MS);
    read_and_print(label, 0);
}

/* Same as transact, but reuses an explicit seq (host resend, §9.3). */
static void resend(const char *label, uint8_t cmd, uint8_t seq,
                   const uint8_t *payload, uint16_t len)
{
    send_req_seq(cmd, seq, payload, len);
    kestrel_delay(T_RECOVER_MS);
    read_and_print(label, 0);
}

/* ---- init and task ------------------------------------------------------ */

void spi_master_test_init(void)
{
    RCC->AHBENR |= RCC_AHBENR_GPIOCEN | RCC_AHBENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_SPI3EN;

    for (uint32_t i = SPI3_FIRST_PIN; i <= SPI3_LAST_PIN; i++) {
        GPIOC->MODER &= ~(3U << (i * 2));
        GPIOC->MODER |= (2U << (i * 2)); // alternate function
        GPIOC->AFR[1] &= ~(0xFU << ((i - 8) * 4));
        GPIOC->AFR[1] |= (SPI3_AF << ((i - 8) * 4));
    }

    GPIOB->BSRR = (1U << CS_PIN); // CS idle high first
    GPIOB->MODER &= ~(3U << (CS_PIN * 2));
    GPIOB->MODER |= (1U << (CS_PIN * 2)); // output

    SPI3->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | (5U << SPI_CR1_BR_Pos);
    SPI3->CR2 = SPI_CR2_DS_0 | SPI_CR2_DS_1 | SPI_CR2_DS_2 | SPI_CR2_FRXTH;
    SPI3->CR1 |= SPI_CR1_SPE;
}

void spi_master_test_task(void *arg)
{
    (void)arg;
    static const uint8_t hello_req[HELLO_REQ_LEN] = { MEC_PROTO_MAJOR, MEC_PROTO_MINOR, 0, 0 };
    static const uint8_t pl_a[] = { 0xde, 0xad };
    static const uint8_t pl_b[] = { 0xbe, 0xef };
    static const uint8_t mask0[IRQ_SET_MASK_REQ_LEN] = { 0x00, 0x00, 0x00, 0x00 };
    static const uint8_t maskx[IRQ_SET_MASK_REQ_LEN] = { 0x80, 0x00, 0x00, 0x00 };
    static const uint8_t ack_boot[IRQ_ACK_REQ_LEN]   = { 0x01, 0x00, 0x00, 0x00,   /* events */
                                                         0x00, 0x00, 0x00, 0x00 }; /* gpio */

    for (uint16_t i = 0; i < BIG_LEN; i++) {
        big[i] = (uint8_t)i;
    }

    kestrel_delay(2000); // time to open picocom after RESET

    put_str("\r\n=== SPI selftest ===\r\n");

    put_str("--- irq (before HELLO) ---\r\n");
    transact("ISTAT", MEC_CMD_IRQ_STATUS, NULL, 0);                      /* ev=01 gpio=00 mask=01, flags=03 */
    transact("MASK0", MEC_CMD_IRQ_SET_MASK, mask0, sizeof(mask0));      /* stored 01 (EC_BOOT forced) */
    transact("MASKX", MEC_CMD_IRQ_SET_MASK, maskx, sizeof(maskx));      /* INVALID_PARAM, len 0 */
    transact("IACK ", MEC_CMD_IRQ_ACK, ack_boot, sizeof(ack_boot));     /* ev=00 mask=01, PA8 high */
    uint8_t ack_seq = last_seq;
    transact("PING ", MEC_CMD_PING, NULL, 0);                            /* flags=02 (FRESH only) */
    resend("IACKR", MEC_CMD_IRQ_ACK, ack_seq, ack_boot, sizeof(ack_boot)); /* CACHED */

    put_str("--- handshake ---\r\n");
    transact("PING ", MEC_CMD_PING, NULL, 0);                    /* expect FRESH */

    transact("HELLO", MEC_CMD_HELLO, hello_req, HELLO_REQ_LEN);  /* proto 1.0 + boot_id */

    put_str("--- respond while NSS low ---\r\n");
    send_req(MEC_CMD_PING, NULL, 0);       /* no gap: read starts right away */
    read_and_print("RD1  ", NSS_HOLD_MS);  /* expect IN_PROGRESS, crc ok */
    kestrel_delay(1);
    read_and_print("RD2  ", 0);            /* expect OK, armed on NSS rise */

    put_str("--- replay cache ---\r\n");
    transact("NEW  ", MEC_CMD_PING, pl_a, sizeof(pl_a));        /* executed, hits=0 */
    uint8_t s = last_seq;
    resend("RESND", MEC_CMD_PING, s, pl_a, sizeof(pl_a));       /* CACHED, hits=1 */
    resend("DIFF ", MEC_CMD_PING, s, pl_b, sizeof(pl_b));       /* executed, hits=1 */

    put_str("--- ISR worst case ---\r\n");
    transact("BIG  ", MEC_CMD_PING, big, BIG_LEN);              /* ISR decodes 212 B */
    resend("BIGRE", MEC_CMD_PING, last_seq, big, BIG_LEN);      /* decode + cached encode 212 B */

    put_str("--- loop ---\r\n");
    for (;;) {
        transact("PING ", MEC_CMD_PING, NULL, 0);                /* expect flags=00 */
        kestrel_delay(500);
    }
}
