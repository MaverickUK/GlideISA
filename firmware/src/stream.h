// Buffer accounting and Pi block handshake. No SDK calls, so it runs in PC tests.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define RING_WORDS   65536u        // 256 KB
#define BLOCK_WORDS  128u          // 512 bytes per DREQ/DACK exchange: a header, then data
#define BLOCK_DATA   (BLOCK_WORDS - 1u)
// Header: check 31-16, reset flag 15, sequence 14-8, data words 7-0 (1 to 127).
// Check: the 32-bit sum of all 128 words, taken with a check of 0, with its two halves XORed.
#define BLOCK_HEADER(check, reset, seq, n) \
    (((uint32_t)(check) << 16) | ((uint32_t)(reset) << 15) | (((seq) & 0x7fu) << 8) | (n))
static inline uint16_t block_check(uint32_t sum) { return (uint16_t)(sum ^ (sum >> 16)); }
#define IDLE_FLUSH_US 200u

typedef struct {
    void (*send)(const uint32_t *block);   // start one DMA of BLOCK_WORDS
    bool (*send_busy)(void);
    void (*set_dreq)(bool on);
    bool (*get_dack)(void);
    void (*link_reset)(void);      // stop DMA, empty the link FIFO
} stream_hal_t;

typedef enum { LINK_IDLE, LINK_SENDING, LINK_RELEASE } link_state_t;

typedef struct {
    const uint32_t *ring;
    const stream_hal_t *hal;
    uint32_t rd;                   // words consumed since reset (wraps at 2^32)
    uint32_t wr;                   // words received since reset
    uint32_t last_wr, last_change_us;
    uint32_t sum;
    bool overflow, test, flush;
    link_state_t link;
    bool fresh;                    // no block delivered since the last reset
    bool stale;                    // the block in flight is from before a reset
    uint8_t seq;
    uint32_t block_data;           // ring words in the block in flight
    uint32_t block[BLOCK_WORDS];   // a copy, so one DMA sends it whole
} stream_t;

void stream_init(stream_t *s, const uint32_t *ring, const stream_hal_t *hal);
void stream_reset(stream_t *s);
void stream_link_down(stream_t *s);    // the Pi went away part-way through a block
void stream_poll(stream_t *s, uint32_t wr, bool pi_ready, uint32_t now_us);
static inline uint32_t stream_used(const stream_t *s) { return s->wr - s->rd; }
static inline uint16_t stream_consumed16(const stream_t *s) { return (uint16_t)(s->rd >> 2); }
