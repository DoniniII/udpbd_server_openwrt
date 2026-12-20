#ifndef UDPBD_H
#define UDPBD_H

#include <stdint.h>

#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define le16_to_cpu(x) __builtin_bswap16(x)
#define cpu_to_le16(x) __builtin_bswap16(x)
#define le32_to_cpu(x) __builtin_bswap32(x)
#define cpu_to_le32(x) __builtin_bswap32(x)
#else
#define le16_to_cpu(x) (x)
#define cpu_to_le16(x) (x)
#define le32_to_cpu(x) (x)
#define cpu_to_le32(x) (x)
#endif

#define UDPBD_PORT            0xBDBD

#define UDPBD_CMD_INFO        0x00
#define UDPBD_CMD_INFO_REPLY  0x01
#define UDPBD_CMD_READ        0x02
#define UDPBD_CMD_READ_RDMA   0x03
#define UDPBD_CMD_WRITE       0x04
#define UDPBD_CMD_WRITE_RDMA  0x05
#define UDPBD_CMD_WRITE_DONE  0x06

#define UDPBD_MAX_SECTOR_READ  512

struct SUDPBDv2_Header {
    uint16_t cmd16;
} __attribute__((__packed__));

static inline uint8_t udpbd_get_cmd(uint16_t cmd16) {
    return le16_to_cpu(cmd16) & 0x1F;
}

static inline uint8_t udpbd_get_cmdid(uint16_t cmd16) {
    return (le16_to_cpu(cmd16) >> 5) & 0x07;
}

static inline uint16_t make_udpbd_hdr(uint8_t cmd, uint8_t cmdid, uint8_t cmdpkt) {
    uint16_t val = (cmd & 0x1F) | ((cmdid & 0x07) << 5) | ((uint16_t)cmdpkt << 8);
    return cpu_to_le16(val);
}

struct SUDPBDv2_InfoRequest {
    struct SUDPBDv2_Header hdr;
} __attribute__((__packed__));

struct SUDPBDv2_InfoReply {
    struct SUDPBDv2_Header hdr;
    uint32_t sector_size;
    uint32_t sector_count;
} __attribute__((__packed__));

struct SUDPBDv2_RWRequest {
    struct SUDPBDv2_Header hdr;
    uint32_t sector_nr;
    uint16_t sector_count;
} __attribute__((__packed__));

struct SUDPBDv2_WriteDone {
    struct SUDPBDv2_Header hdr;
    int32_t result;
} __attribute__((__packed__));

union block_type {
    uint32_t bt;
};

static inline uint8_t udpbd_get_block_shift(uint32_t bt) {
    return le32_to_cpu(bt) & 0x0F;
}

static inline uint16_t udpbd_get_block_count(uint32_t bt) {
    return (le32_to_cpu(bt) >> 4) & 0x1FF;
}

static inline uint32_t make_block_type(uint32_t shift, uint32_t count) {
    uint32_t val = (shift & 0x0F) | ((count & 0x1FF) << 4);
    return cpu_to_le32(val);
}

#define UDP_MAX_PAYLOAD  1472
#define RDMA_MAX_PAYLOAD (UDP_MAX_PAYLOAD - sizeof(struct SUDPBDv2_Header) - sizeof(union block_type))

struct SUDPBDv2_RDMA {
    struct SUDPBDv2_Header hdr;
    union block_type bt;
    uint8_t data[RDMA_MAX_PAYLOAD];
} __attribute__((__packed__));

#endif
