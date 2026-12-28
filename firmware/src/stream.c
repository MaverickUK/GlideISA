#include "stream.h"

// The Pi clocks each block out at its own pace, so a block that has been offered is always
// finished. A reset only marks it stale. Cutting it short would leave the two sides out of step.
void stream_reset(stream_t *s) {
    s->rd = s->wr = s->last_wr = 0;
    s->sum = 0;
    s->overflow = s->flush = false;
    s->fresh = true;
    s->stale = s->link == LINK_SENDING;
    s->old_piece = (s->link == LINK_SENDING && s->turn) || s->link >= LINK_PIECE;
    s->hal->feed_stop();
    s->pw = s->pr = s->readable = 0;
    s->feeding = false;
    s->last_piece = -1;
}

void stream_init(stream_t *s, const uint32_t *ring, const stream_hal_t *hal) {
    *s = (stream_t){ .ring = ring, .hal = hal };
    hal->set_dreq(false);
    hal->link_reset();
    stream_reset(s);
}

void stream_link_down(stream_t *s) {
    if (s->link == LINK_IDLE) return;
    s->hal->set_dreq(false);
    if (s->link >= LINK_PIECE) s->hal->turn_end(false);
    s->hal->link_reset();
    s->link = LINK_IDLE;               // rd has not moved, so the data is sent again
    s->stale = false;
}

static void offer_block(stream_t *s, uint32_t words) {
    uint32_t sum = 0;
    for (uint32_t i = 0; i < BLOCK_DATA; i++)
        sum += s->block[1 + i] = i < words ? s->ring[(s->rd + i) % RING_WORDS] : 0;
    sum += BLOCK_HEADER(0, s->fresh, s->seq, words);
    s->block[0] = BLOCK_HEADER(block_check(sum), s->fresh, s->seq, words);
    s->block_data = words;
    s->turn = !words;
    s->stale = s->old_piece = false;
    s->hal->send(s->block);
    s->hal->set_dreq(true);
    s->link = LINK_SENDING;
}

static bool piece_good(const uint32_t *p) {
    uint32_t sum = p[0] & 0xffff;
    for (uint32_t i = 1; i < PIECE_WORDS; i++) sum += p[i];
    return p[0] >> 16 == block_check(sum) && (p[0] & 0x7ff) <= PIECE_DATA;
}

// Counted as readable only once the DMA is running, so the PC never reads an empty port.
static void poll_feed(stream_t *s) {
    if (s->feeding) {
        if (s->hal->feed_busy()) return;
        s->feeding = false;
        s->pr++;
    }
    if (s->pr == s->pw) return;
    const uint32_t *p = s->piece[s->pr % PIECE_SLOTS];
    uint32_t n = p[0] & 0x7ff;
    s->hal->feed(p + 1, n);
    s->feeding = true;
    s->readable += n * 2;
}

static void poll_link(stream_t *s, uint32_t now_us) {
    switch (s->link) {
    case LINK_IDLE: {
        if (s->overflow || s->test) return;              // nothing new
        // Until the Pi has seen a reset, whatever it wants to send is from before it.
        if (!s->fresh && s->pw - s->pr < PIECE_SLOTS && s->hal->get_request()) {
            if (!s->hal->get_dack()) offer_block(s, 0);
            return;
        }
        uint32_t used = stream_used(s);
        if (!used) { s->flush = false; return; }
        bool idle = (uint32_t)(now_us - s->last_change_us) >= IDLE_FLUSH_US;
        if (used < BLOCK_DATA && !s->flush && !idle) return;
        if (s->hal->get_dack()) return;                  // Pi still finishing the last block
        offer_block(s, used < BLOCK_DATA ? used : BLOCK_DATA);
        return;
    }
    case LINK_SENDING:
        if (s->hal->send_busy() || !s->hal->get_dack()) return;
        s->seq++;
        if (s->turn) {
            s->taking = s->piece[s->pw % PIECE_SLOTS];
            s->hal->turn(s->taking);
            s->hal->set_dreq(false);                     // the lines are free: the Pi may drive them
            s->link = LINK_PIECE;
            s->stale = false;
            return;
        }
        if (!s->stale) { s->rd += s->block_data; s->fresh = false; }
        s->stale = false;
        s->hal->set_dreq(false);
        s->link = LINK_RELEASE;
        return;
    case LINK_RELEASE:
        if (!s->hal->get_dack()) s->link = LINK_IDLE;
        return;
    case LINK_PIECE:
        if (!s->hal->turn_done()) return;
        if (!piece_good(s->taking)) { s->link = LINK_PIECE_BAD; return; }
        if ((s->taking[0] & 0x7ff) && !s->old_piece && (int)(s->taking[0] >> 11 & 31) != s->last_piece) {
            s->last_piece = s->taking[0] >> 11 & 31;
            s->pw++;
        }
        s->hal->set_dreq(true);                          // it arrived
        s->link = LINK_PIECE_ACK;
        return;
    case LINK_PIECE_BAD:                                 // the Pi drops READY and starts again
        return;
    case LINK_PIECE_ACK:
        if (s->hal->get_dack()) return;                  // the Pi let go of the lines before this
        s->hal->set_dreq(false);
        s->hal->turn_end(true);
        s->old_piece = false;
        s->link = LINK_IDLE;
        return;
    }
}

static void poll_test(stream_t *s) {
    if (s->link == LINK_SENDING) s->stale = true;
    uint32_t n = stream_used(s);
    if (n > 1024) n = 1024;            // stay responsive
    for (uint32_t i = 0; i < n; i++) s->sum += s->ring[(s->rd + i) % RING_WORDS];
    s->rd += n;
}

void stream_poll(stream_t *s, uint32_t wr, bool pi_ready, uint32_t now_us) {
    s->wr = wr;
    if (wr != s->last_wr) { s->last_wr = wr; s->last_change_us = now_us; }
    if (stream_used(s) > RING_WORDS) s->overflow = true; // data lost: wait for a reset
    if (pi_ready) poll_link(s, now_us);
    else stream_link_down(s);
    poll_feed(s);
    if (s->test && !s->overflow) poll_test(s);
}
