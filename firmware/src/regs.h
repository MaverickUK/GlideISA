// Host-visible ports, relative to the I/O base. 16-bit accesses only.
#pragma once
// Writes with SA4 = 0 (+0x00..+0x0E): command stream, always in whole dwords.
// "rep outsw" to +0x00 and 32-bit OUTs (which hit +0x00 then +0x02) both work.
// Reads with SA4 = 0: the picture coming back, "rep insw" from +0x00. Only as much as REG_READABLE allows.
// SA4 = 1: registers
#define REG_ID        0x10  // R  0x4733
#define REG_CONTROL   0x10  // W  bits below, plus a token in bits 15:8
#define REG_VERSION   0x12  // R
#define REG_STATUS    0x14  // R  bits below; bits 15:8 echo the last finished token
#define REG_CONSUMED  0x16  // R  16-byte units taken from the buffer, modulo 65536
#define REG_SWAPS     0x18  // R  buffer swaps finished by the Pi, modulo 65536
#define REG_SCRATCH   0x1A  // RW
#define REG_SUM_LO    0x1C  // R  test mode: 32-bit sum of every dword received
#define REG_READABLE  0x1C  // R  otherwise: 16-bit words made ready to read back since the reset, modulo 65536
#define REG_SUM_HI    0x1E  // R

#define CARD_ID       0x4733
#define FW_VERSION    0x0003  // 3 can read the picture back

#define CTL_RESET     0x0001  // empty the buffer, zero CONSUMED and the sum
#define CTL_TEST      0x0002  // 1 = sum the data here, do not send it to the Pi
#define CTL_CLEAR_ERR 0x0004
#define CTL_FLUSH     0x0008  // send a part-filled block to the Pi now

#define ST_PI_READY   0x0001
#define ST_OVERFLOW   0x0002  // the host ignored CONSUMED; data was lost
#define ST_EMPTY      0x0004
#define ST_TEST       0x0008

#define BUFFER_BYTES  (256u * 1024u)
