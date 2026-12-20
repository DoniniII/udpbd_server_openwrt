#ifndef UDPBD_H
#define UDPBD_H

#include <stdint.h>

#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define UDPBD_BIG_ENDIAN 1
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
    union
    {
        uint16_t cmd16;
        struct
        {
#ifdef UDPBD_BIG_ENDIAN
            uint16_t cmdpkt : 8;
            uint16_t cmdid  : 3;
            uint16_t cmd    : 5;
#else
            uint16_t cmd    : 5;
            uint16_t cmdid  : 3;
            uint16_t cmdpkt : 8;
#endif
        };
    };
} __attribute__((__packed__));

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

union block_type
{
    uint32_t bt;
    struct
    {
#ifdef UDPBD_BIG_ENDIAN
        uint32_t spare       : 19;
        uint32_t block_count :  9;
        uint32_t block_shift :  4;
#else
        uint32_t block_shift :  4;
        uint32_t block_count :  9;
        uint32_t spare       : 19;
#endif
    };
};

#define UDP_MAX_PAYLOAD  1472
#define RDMA_MAX_PAYLOAD (UDP_MAX_PAYLOAD - sizeof(struct SUDPBDv2_Header) - sizeof(union block_type))

struct SUDPBDv2_RDMA {
	struct SUDPBDv2_Header hdr;
    union block_type bt;
    uint8_t data[RDMA_MAX_PAYLOAD];
} __attribute__((__packed__));

#endif
