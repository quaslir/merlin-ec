#include "spi_slave.h"
#include "merlin/bytes.h"
#include "merlin/crc32.h"
#include "merlin/frame.h"
#include "merlin/status.h"
#include "stm32f3xx.h"
#include <cmsis_gcc.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include "kestrel/critical.h"
#include "system/link_state.h"
#include "system/reset_cause.h"
#define SPI_FRAME_MAX 256U

static uint8_t tx_buf[256];
static volatile uint8_t rx_buf[SPI_FRAME_MAX];
static uint8_t req_buf[SPI_FRAME_MAX];
static volatile uint16_t last_rx_len;
static volatile uint16_t tx_len;
static mec_frame_t req, rx_frame;
static volatile uint32_t spi_req_ok = 0;
static volatile uint32_t rx_dropped_busy = 0;
static volatile uint32_t rx_bad_crc = 0;
static volatile uint32_t rx_bad_frame = 0;
static volatile spi_req_state_t req_state = SPI_REQ_NONE;
static mec_frame_t pending_resp;
static volatile bool resp_pending = false;
static volatile uint32_t isr_max_cycles = 0;

// cache

static mec_frame_t cache_req, cache_resp;
static volatile bool cache_valid;
static volatile uint32_t spi_replay_hits = 0;

static void spi_arm(void)
{
    SPI2->CR1 = 0; // disable SPI
    SPI2->CR2 = SPI_CR2_DS_0 | SPI_CR2_DS_1 | SPI_CR2_DS_2 | SPI_CR2_FRXTH;

    DMA1_Channel4->CCR = 0;
    DMA1_Channel4->CMAR = (uint32_t)rx_buf;    // where memory
    DMA1_Channel4->CNDTR = SPI_FRAME_MAX;      // bytes
    DMA1_Channel4->CCR = DMA_CCR_MINC;         // per - memory
    DMA1_Channel4->CPAR = (uint32_t)&SPI2->DR; // where from

    DMA1_Channel5->CCR = 0;
    DMA1_Channel5->CMAR = (uint32_t)tx_buf;
    DMA1_Channel5->CNDTR = SPI_FRAME_MAX;
    DMA1_Channel5->CCR = DMA_CCR_MINC | DMA_CCR_DIR;
    DMA1_Channel5->CPAR = (uint32_t)&SPI2->DR;

    SPI2->CR2 |= SPI_CR2_RXDMAEN;
    DMA1_Channel4->CCR |= DMA_CCR_EN;
    DMA1_Channel5->CCR |= DMA_CCR_EN;
    SPI2->CR2 |= SPI_CR2_TXDMAEN;

    SPI2->CR1 |= SPI_CR1_SPE; // spi enable
}

static void spi_set_armed(uint8_t cmd, uint8_t seq, uint8_t status, uint8_t flags,
                          const uint8_t *payload, uint16_t len)
{
    mec_frame_t frame;
    frame.sof = MEC_FRAME_SOF_RESP;
    frame.cmd = cmd;
    frame.seq = seq;
    frame.status = status;
    frame.flags = flags;
    frame.len = len;
    if (len > 0 && len <= MEC_FRAME_MAX_PAYLOAD) {
        memcpy(frame.payload, payload, len);
    }
    int result = mec_frame_encode(&frame, tx_buf, sizeof(tx_buf));

    if (result < 0)
        return;
    if (result < tx_len) {
        memset(tx_buf + result, 0, tx_len - result);
    }
    tx_len = (uint16_t)result;
}
static bool cache_match(const mec_frame_t *frame)
{
    if (!cache_valid)
        return false;
    if (frame->cmd != cache_req.cmd)
        return false;
    if (frame->seq != cache_req.seq)
        return false;
    if (frame->len != cache_req.len)
        return false;

    if (memcmp(frame->payload, cache_req.payload, frame->len) != 0)
        return false;
    return true;
}

static void frame_copy(mec_frame_t *dst, const mec_frame_t *src)
{
    dst->sof = src->sof;
    dst->cmd = src->cmd;
    dst->flags = src->flags;
    dst->seq = src->seq;
    dst->status = src->status;

    dst->len = src->len;
    if (src->len > MEC_FRAME_MAX_PAYLOAD) {
        dst->len = 0;
        return;
    }
    memcpy(dst->payload, src->payload, dst->len);
}

void spi_slave_nss_irq(void)
{
    if (!(EXTI->PR & EXTI_PR_PR12))
        return; // check the line
    EXTI->PR = EXTI_PR_PR12;
    last_rx_len = (uint16_t)(SPI_FRAME_MAX - DMA1_Channel4->CNDTR);

    memcpy(req_buf, (const uint8_t *)rx_buf, last_rx_len);

    if (last_rx_len > 0 && req_buf[0] == MEC_FRAME_SOF_REQ) {
        int r = mec_frame_decode(req_buf, last_rx_len, MEC_FRAME_SOF_REQ, &rx_frame);
        uint8_t cmd = (last_rx_len > MEC_FRAME_OFF_CMD) ? req_buf[MEC_FRAME_OFF_CMD] : 0;
        uint8_t seq = (last_rx_len > MEC_FRAME_OFF_SEQ) ? req_buf[MEC_FRAME_OFF_SEQ] : 0;
        switch (r) {
        case MEC_FRAME_OK:
            if (cache_match(&rx_frame)) {
                spi_set_armed(cache_resp.cmd, cache_resp.seq, cache_resp.status,
                              link_state_flags() | MEC_FLAG_CACHED, cache_resp.payload,
                              cache_resp.len);
                spi_replay_hits++;
            } else if (req_state != SPI_REQ_NONE) {
                rx_dropped_busy++;
            } else {
                spi_set_armed(rx_frame.cmd, rx_frame.seq, MEC_STATUS_IN_PROGRESS,
                              link_state_flags(), NULL, 0);
                frame_copy(&req, &rx_frame);
                req_state = SPI_REQ_READY;
            }

            spi_req_ok++;
            break;
        case MEC_FRAME_ERR_CRC:
            spi_set_armed(cmd, seq, MEC_STATUS_BAD_CRC, link_state_flags(), NULL, 0);
            rx_bad_crc++;
            break;
        default:
            spi_set_armed(cmd, seq, MEC_STATUS_BAD_FRAME, link_state_flags(), NULL, 0);
            rx_bad_frame++;
            break;
        }
    }
    /* otherwise: plain read, keep the armed frame */

    if (resp_pending) {
        spi_set_armed(pending_resp.cmd, pending_resp.seq, pending_resp.status, pending_resp.flags,
                      pending_resp.payload, pending_resp.len);
        resp_pending = false;
        req_state = SPI_REQ_NONE;
    }
    // clear TX FIFO
    RCC->APB1RSTR |= RCC_APB1RSTR_SPI2RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_SPI2RST;
    // rearm spi
    spi_arm();
}

void spi_slave_init(void)
{
    // enable clocls
    RCC->AHBENR |= RCC_AHBENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_SPI2EN;
    RCC->AHBENR |= RCC_AHBENR_DMA1EN; // dma clock

    for (uint32_t i = 12; i <= 15; i++) {
        GPIOB->MODER &= ~(3U << (i * 2));          // clear the mode
        GPIOB->MODER |= (2U << (i * 2));           // alternate function
        GPIOB->AFR[1] &= ~(0xFU << ((i - 8) * 4)); // clear AF
        GPIOB->AFR[1] |= (5U << ((i - 8) * 4));
    }

    GPIOB->OSPEEDR |= (3U << (14 * 2));
    spi_set_armed(0x00, 0, MEC_STATUS_NO_REQUEST, link_state_flags(), NULL, 0);
    spi_arm();
    // enable external interrupts
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    SYSCFG->EXTICR[3] &= ~SYSCFG_EXTICR4_EXTI12;
    SYSCFG->EXTICR[3] |= SYSCFG_EXTICR4_EXTI12_PB;
    EXTI->RTSR |= EXTI_RTSR_TR12; // interrupt on rising edge
    EXTI->IMR |= EXTI_IMR_MR12;   // allow the line

    /* cycle counter for ISR timing */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    NVIC_SetPriority(EXTI15_10_IRQn, 5);
    NVIC_EnableIRQ(EXTI15_10_IRQn);
}

bool spi_slave_take_request(mec_frame_t *out)
{
    bool result = false;
    KESTREL_CRITICAL
    {
        if (req_state == SPI_REQ_READY) {
            frame_copy(out, &req);
            req_state = SPI_REQ_TAKEN;
            result = true;
        }
    }
    return result;
}

void spi_slave_respond(const mec_frame_t *resp)
{
    if (!resp)
        return;
    KESTREL_CRITICAL
    {
        frame_copy(&cache_req, &req);
        frame_copy(&cache_resp, resp);
        cache_valid = true;
        if (GPIOB->IDR & (1U << 12)) { // check NSS

            spi_set_armed(resp->cmd, resp->seq, resp->status, resp->flags, resp->payload,
                          resp->len);
            req_state = SPI_REQ_NONE;
        } else {
            frame_copy(&pending_resp, resp);
            resp_pending = true;
        }
    }
}

uint16_t spi_slave_last_rx_len(void)
{
    return last_rx_len;
}

uint32_t spi_slave_req_ok(void)
{
    return spi_req_ok;
}
uint32_t spi_slave_replay_hits(void)
{
    return spi_replay_hits;
}

void spi_slave_get_stats(spi_slave_stats_t *stats)
{
    KESTREL_CRITICAL
    {
        stats->rx_frames = spi_req_ok;
        stats->cache_replays = spi_replay_hits;
        stats->rx_bad_crc = rx_bad_crc;
        stats->rx_dropped_busy = rx_dropped_busy;
        stats->rx_bad_frame = rx_bad_frame;
    }
}
