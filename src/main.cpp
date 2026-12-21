#define _FILE_OFFSET_BITS 64
#include <endian.h>

#include <iostream>
#include <exception>
#include <stdexcept>

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

#include "udpbd.h"

#define BUFLEN  2048

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#define loff_t __int64
#define SENDTO(s, buf, len, flags, addr, addrlen) sendto(s, (const char*)(buf), len, flags, addr, addrlen)
#define SETSOCKOPT(s, lvl, opt, val, vlen) setsockopt(s, lvl, opt, (char*)(val), vlen)
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#define SENDTO(s, buf, len, flags, addr, addrlen) sendto(s, buf, len, flags, addr, addrlen)
#define SETSOCKOPT(s, lvl, opt, val, vlen) setsockopt(s, lvl, opt, val, vlen)
#endif

#if defined(__MINGW32__)
#define open _open
#define read _read
#define write _write
#define close _close
#define lseek64 _lseeki64
#endif

#if defined(__APPLE__) || defined(__FreeBSD__)
#include <sys/ioctl.h>
#include <sys/disk.h>
#define lseek64 lseek
#define loff_t off_t
#endif

#if defined(__APPLE__)
#define _DARWIN_USE_64_BIT_INODE 1
#endif

using namespace std;


/*
 * class CBlockDevice
 */
class CBlockDevice
{
public:
    CBlockDevice(const char *sFileName) : _read_only(false) {
        // Open the selected file.
        // This file will be used as the Block Device
        _fp = open(sFileName, _read_only ? O_RDONLY : O_RDWR);
        if (_fp < 0) {
            _read_only = true;

            _fp = open(sFileName, _read_only ? O_RDONLY : O_RDWR);
            if (_fp < 0)
                throw runtime_error(string("unable to open file ") + sFileName);
        }

        // Get the size of the file
        _fsize = lseek64(_fp, 0, SEEK_END);
        lseek64(_fp, 0, SEEK_SET);
#if defined(__APPLE__)
        if (_fsize == 0) {
            uint64_t blockCount;
            uint32_t blockSize;
            ioctl(_fp, DKIOCGETBLOCKCOUNT, &blockCount);
            ioctl(_fp, DKIOCGETBLOCKSIZE, &blockSize);
            _fsize = blockCount * blockSize;
        }
#elif defined(__FreeBSD__)
        if (_fsize == 0) {
            uint64_t mediaSize;
            ioctl(_fp, DIOCGMEDIASIZE, &mediaSize);
            _fsize = mediaSize;
        }
#endif

        printf("Opened '%s' as Block Device\n", sFileName);
        printf(" - %s\n", _read_only ? "read-only" : "read/write");
        printf(" - size = %ldMB / %ldMiB\n", _fsize / (1000*1000), _fsize / (1024*1024));
    }

    ~CBlockDevice() {
        close(_fp);
    }

    void seek(uint32_t sector) {
        loff_t offset = (loff_t)sector * 512;
        //printf("seek %d * 512 = %ld\n", sector, offset);
        lseek64(_fp, offset, SEEK_SET);
    }

    void read(void *data, size_t size) {
        ssize_t rv = ::read(_fp, data, size);
        if (rv != size)
            printf("read error %ld != %ld\n", rv, size);
    }

    void write(const void *data, size_t size) {
        ssize_t rv = ::write(_fp, data, size);
        //printf("write %ld\n", size);
        if (rv != size)
            printf("write error %ld != %ld\n", rv, size);
    }

    uint32_t get_sector_size()  {return 512;}
    uint32_t get_sector_count() {return _fsize/512;}

private:
    int _fp;
    bool _read_only;
    loff_t _fsize;
};

/*
 * class CUDPBDServer
 */
class CUDPBDServer
{
public:
    CUDPBDServer(class CBlockDevice &bd) : _bd(bd), _block_shift(0), _total_read(0), _total_write(0) {
        set_block_shift(5); // 128b blocks
        struct sockaddr_in si_me;

#if defined(_WIN32)
        WSADATA wsaData;
        if (WSAStartup(MAKEWORD(2,2), &wsaData) != 0) {
            throw runtime_error("WSAStartup failed");
        }
#endif

        //create a UDP socket
        if ((s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)) == -1) {
            throw runtime_error("socket");
        }

        //bind socket to port
        memset((char *) &si_me, 0, sizeof(si_me));
        si_me.sin_family = AF_INET;
        si_me.sin_port = htons(UDPBD_PORT);
        si_me.sin_addr.s_addr = htonl(INADDR_ANY);
        if (::bind(s, (struct sockaddr*)&si_me, sizeof(si_me) ) == -1) {
            throw runtime_error("bind");
        }

        // Enable broadcasts
        int broadcastEnable=1;
        SETSOCKOPT(s, SOL_SOCKET, SO_BROADCAST, &broadcastEnable, sizeof(broadcastEnable));
    }

    ~CUDPBDServer() {
#if defined(_WIN32)
        closesocket(s);
        WSACleanup();
#else
        close(s);
#endif
    }

    void run() {
        struct sockaddr_in si_other;
        socklen_t slen = sizeof(si_other);
        int recv_len;
        char buf[BUFLEN];

        printf("Server running on port %d (0x%x)\n", UDPBD_PORT, UDPBD_PORT);

        // Start server loop
        while (1) {
            // Receive command from ps2
            if ((recv_len = recvfrom(s, buf, BUFLEN, 0, (struct sockaddr *) &si_other, &slen)) == -1) {
                throw runtime_error("recvfrom");
            }

            struct SUDPBDv2_Header *hdr = (struct SUDPBDv2_Header *)buf;

            // Process command
            switch (hdr->get_cmd()) {
                case UDPBD_CMD_INFO:
                    handle_cmd_info(si_other, (struct SUDPBDv2_InfoRequest *)buf);
                    break;
                case UDPBD_CMD_READ:
                    handle_cmd_read(si_other, (struct SUDPBDv2_RWRequest *)buf);
                    break;
                case UDPBD_CMD_WRITE:
                    handle_cmd_write(si_other, (struct SUDPBDv2_RWRequest *)buf);
                    break;
                case UDPBD_CMD_WRITE_RDMA:
                    handle_cmd_write_rdma(si_other, (struct SUDPBDv2_RDMA *)buf);
                    break;
                default:
                    printf("Invalid cmd: 0x%x\n", hdr->get_cmd());
            };
        }
    }

private:
    void print_stats() {
        printf("Total read: %ld KiB, total write: %ld KiB", _total_read/1024, _total_write/1024);
        fflush(stdout);
    }

    void set_block_shift(uint32_t shift) {
        if (shift != _block_shift) {
            _block_shift       = shift;
            _block_size        = 1 << (_block_shift + 2);
            _blocks_per_packet = RDMA_MAX_PAYLOAD / _block_size;
            _blocks_per_sector = _bd.get_sector_size() / _block_size;
            //printf("Block size changed to %d\n", _block_size);
        }
    }

    void set_block_shift_sectors(uint32_t sectors) {
        // Optimize for:
        // 1 - the least number of network packets
        // 2 - the largest block size (faster on the ps2)
        uint32_t shift;
        uint32_t size = sectors * 512;
        uint32_t packetsMIN  = (size + 1440 - 1) / 1440;
        uint32_t packets128 = (size + 1408 - 1) / 1408;
        uint32_t packets256 = (size + 1280 - 1) / 1280;
        uint32_t packets512 = (size + 1024 - 1) / 1024;

        if (packets512 == packetsMIN)
            shift = 7; // 512 byte blocks
        else if (packets256 == packetsMIN)
            shift = 6; // 256 byte blocks
        else if (packets128 == packetsMIN)
            shift = 5; // 128 byte blocks
        else
            shift = 3; //  32 byte blocks

        set_block_shift(shift);
    }

        void handle_cmd_info(struct sockaddr_in &si_other, struct SUDPBDv2_InfoRequest *request) {
        struct SUDPBDv2_InfoReply reply;

    #if defined(_WIN32)
        char *str = inet_ntoa(si_other.sin_addr);
    #else
        char str[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &si_other.sin_addr, str, INET_ADDRSTRLEN);
    #endif

        printf("\rUDPBD_CMD_INFO from %s\n", str);
        print_stats();

        // Reply header e info (convertidos para Little-Endian)
        reply.hdr.set(UDPBD_CMD_INFO_REPLY, request->hdr.get_cmdid(), 1);
        reply.sector_size  = htole32(_bd.get_sector_size());
        reply.sector_count = htole32(_bd.get_sector_count());

        // Send packet to ps2
        if (SENDTO(s, &reply, sizeof(reply), 0, (struct sockaddr*) &si_other, sizeof(si_other)) == -1) {
            throw runtime_error("sendto");
        }
    }


    void handle_cmd_read(struct sockaddr_in &si_other, struct SUDPBDv2_RWRequest *request) {
                struct SUDPBDv2_RDMA reply;
        uint8_t  cmdid        = request->hdr.get_cmdid();
        uint32_t sector_nr    = le32toh(request->sector_nr);
        uint16_t sector_count = le16toh(request->sector_count);

        printf("\rUDPBD_CMD_READ(cmdId=%d, startSector=%u, sectorCount=%u)\n", cmdid, sector_nr, sector_count);

        set_block_shift_sectors(sector_count);

        uint32_t blocks_left = sector_count * _blocks_per_sector;
        _total_read += blocks_left * _block_size;
        print_stats();

        _bd.seek(sector_nr);

        uint8_t pkt = 1;
        while (blocks_left > 0) {
            uint16_t bc = (blocks_left > _blocks_per_packet) ? _blocks_per_packet : blocks_left;
            blocks_left -= bc;

            reply.hdr.set(UDPBD_CMD_READ_RDMA, cmdid, pkt++);
            reply.bt.set(_block_shift, bc);

            _bd.read(reply.data, bc * _block_size);

            if (SENDTO(s, &reply, sizeof(struct SUDPBDv2_Header) + 4 + (bc * _block_size), 0, (struct sockaddr*) &si_other, sizeof(si_other)) == -1) {
                throw runtime_error("sendto");
            }
        }
   }
 
        void handle_cmd_write(struct sockaddr_in &si_other, struct SUDPBDv2_RWRequest *request) {
        uint8_t  cmdid        = request->hdr.get_cmdid();
        uint32_t sector_nr    = le32toh(request->sector_nr);
        uint16_t sector_count = le16toh(request->sector_count);

        printf("\rUDPBD_CMD_WRITE(cmdId=%d, startSector=%u, sectorCount=%u)\n", cmdid, sector_nr, sector_count);

        _bd.seek(sector_nr);
        _write_size_left = sector_count * 512;

        _total_write += _write_size_left;
        print_stats();
    }


        void handle_cmd_write_rdma(struct sockaddr_in &si_other, struct SUDPBDv2_RDMA *request) {
                size_t size = request->bt.get_count() * (1 << (request->bt.get_shift() + 2));

        _bd.write(request->data, size);
        _write_size_left -= size;
        if (_write_size_left == 0) {
            struct SUDPBDv2_WriteDone reply;
            uint8_t cmdid = request->hdr.get_cmdid();

            reply.hdr.set(UDPBD_CMD_WRITE_DONE, cmdid, cmdid + 1);
            reply.result = 0;

            if (SENDTO(s, &reply, sizeof(reply), 0, (struct sockaddr*) &si_other, sizeof(si_other)) == -1) {
                throw runtime_error("sendto");
            }
        }

    }


    class CBlockDevice &_bd;
    uint32_t _block_shift;
    uint32_t _block_size;
    uint32_t _blocks_per_packet;
    uint32_t _blocks_per_sector;
    int s;

    uint64_t _total_read;
    uint64_t _total_write;

    uint32_t _write_size_left;
};

int main(int argc, char * argv[])
{
    if (argc < 2) {
        printf("Usage:\n");
        printf("  %s <file>\n", argv[0]);
        return -1;
    }

    try {
        class CBlockDevice bd(argv[1]);
        class CUDPBDServer srv(bd);
        srv.run();
    } catch (exception& e) {
        cout<<e.what()<<'\n';
        return -2;
    }

    return 0;
}
