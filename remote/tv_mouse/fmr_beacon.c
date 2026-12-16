/*
 * fmr_beacon.c - Freestanding 4KB static AArch64 LAN discovery + mDNS responder
 * for Pixel 8 Android TV ("Find My TV Remote" on ANY Wi-Fi network!)
 *
 * 1. UDP port 8766: replies "FMR_PONG:Pixel8TV:8765" to "FMR_PING" broadcasts
 *    (used by FindTvRemote.apk on any Android phone for <50ms zero-config discovery)
 * 2. Multicast 224.0.0.251:5353 (mDNS): answers A-record queries for "pixel8tv.local"
 *    with Pixel 8's current wlan0 IPv4 address, so http://pixel8tv.local:8765 works
 *    automatically on iPhone, Mac, Windows, and Android on ANY Wi-Fi!
 */

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long      u64;
typedef signed short       s16;
typedef signed int         s32;
typedef signed long        s64;

/* Linux AArch64 syscalls */
#define SYS_ioctl           29
#define SYS_close           57
#define SYS_ppoll           73
#define SYS_nanosleep       101
#define SYS_socket          198
#define SYS_bind            200
#define SYS_sendto          206
#define SYS_recvfrom        207
#define SYS_setsockopt      208

#define AF_INET             2
#define SOCK_DGRAM          2
#define SOL_SOCKET          1
#define SO_REUSEADDR        2
#define SO_BROADCAST        6
#define SO_REUSEPORT        15
#define IPPROTO_IP          0
#define IP_ADD_MEMBERSHIP   35
#define POLLIN              0x0001
#define SIOCGIFADDR         0x8915UL

struct sockaddr_in {
    u16 sin_family;
    u16 sin_port;
    u32 sin_addr;
    u8  sin_zero[8];
};

struct ip_mreq {
    u32 imr_multiaddr;
    u32 imr_interface;
};

struct pollfd {
    s32 fd;
    s16 events;
    s16 revents;
};

struct timespec {
    s64 tv_sec;
    s64 tv_nsec;
};

struct ifreq_addr {
    char ifr_name[16];
    struct sockaddr_in ifr_addr;
    u8 pad[8];
};

static inline s64 sys1(u64 n, u64 a0) {
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8) : "memory", "cc");
    return (s64)x0;
}

static inline s64 sys2(u64 n, u64 a0, u64 a1) {
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1) : "memory", "cc");
    return (s64)x0;
}

static inline s64 sys3(u64 n, u64 a0, u64 a1, u64 a2) {
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    register u64 x2 __asm__("x2") = a2;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory", "cc");
    return (s64)x0;
}

static inline s64 sys5(u64 n, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4) {
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    register u64 x2 __asm__("x2") = a2;
    register u64 x3 __asm__("x3") = a3;
    register u64 x4 __asm__("x4") = a4;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4) : "memory", "cc");
    return (s64)x0;
}

static inline s64 sys6(u64 n, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5) {
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    register u64 x2 __asm__("x2") = a2;
    register u64 x3 __asm__("x3") = a3;
    register u64 x4 __asm__("x4") = a4;
    register u64 x5 __asm__("x5") = a5;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc");
    return (s64)x0;
}

static void zero_mem(void *p, u64 n) {
    volatile u8 *b = (volatile u8 *)p;
    for (u64 i = 0; i < n; i++) b[i] = 0;
}

static inline u16 htons_u16(u16 x) {
    return (u16)((x >> 8) | (x << 8));
}

static u32 get_iface_ip(int sock, const char *ifname) {
    struct ifreq_addr ifr;
    zero_mem(&ifr, sizeof(ifr));
    for (int i = 0; i < 15 && ifname[i]; i++) ifr.ifr_name[i] = ifname[i];
    if (sys3(SYS_ioctl, (u64)sock, SIOCGIFADDR, (u64)&ifr) == 0) {
        return ifr.ifr_addr.sin_addr;
    }
    return 0;
}

static u32 get_local_ipv4(int sock) {
    u32 ip = get_iface_ip(sock, "wlan0");
    if (ip != 0) return ip;
    ip = get_iface_ip(sock, "eth0");
    if (ip != 0) return ip;
    return get_iface_ip(sock, "ap0");
}

static int eq_ci(u8 a, u8 b) {
    if (a >= 'A' && a <= 'Z') a = (u8)(a + 32);
    if (b >= 'A' && b <= 'Z') b = (u8)(b + 32);
    return a == b;
}

/* Check if mDNS query asks for "pixel8tv.local" (wire: \x08pixel8tv\x05local\x00) */
static int is_pixel8tv_mdns_query(const u8 *buf, int len) {
    if (len < 30) return 0;
    /* Must be standard query (QR bit = 0) and QDCOUNT >= 1 */
    if ((buf[2] & 0x80) != 0) return 0;
    int qd = ((int)buf[4] << 8) | buf[5];
    if (qd < 1) return 0;

    static const u8 want[] = {
        8, 'p','i','x','e','l','8','t','v',
        5, 'l','o','c','a','l', 0
    };
    int pos = 12;
    for (int q = 0; q < qd && pos < len - 4; q++) {
        if (pos + 16 <= len) {
            int ok = 1;
            for (int k = 0; k < 16; k++) {
                if (!eq_ci(buf[pos + k], want[k])) { ok = 0; break; }
            }
            if (ok) {
                int qtype = ((int)buf[pos + 16] << 8) | buf[pos + 17];
                /* Type A (1) or ANY (255) */
                if (qtype == 1 || qtype == 255) return 1;
            }
        }
        /* Skip name */
        while (pos < len) {
            u8 l = buf[pos];
            if (l == 0) { pos++; break; }
            if ((l & 0xC0) == 0xC0) { pos += 2; break; }
            pos += 1 + l;
        }
        pos += 4; /* QTYPE + QCLASS */
    }
    return 0;
}

static void send_mdns_reply(int fd, u32 ipv4_net) {
    if (ipv4_net == 0) return;
    u8 pkt[42];
    zero_mem(pkt, sizeof(pkt));
    /* Header: ID=0, Flags=0x8400 (Response, Authoritative), ANCOUNT=1 */
    pkt[2] = 0x84; pkt[3] = 0x00;
    pkt[7] = 0x01;
    /* Name: \x08pixel8tv\x05local\x00 */
    static const u8 nm[] = {
        8, 'p','i','x','e','l','8','t','v',
        5, 'l','o','c','a','l', 0
    };
    for (int i = 0; i < 16; i++) pkt[12 + i] = nm[i];
    /* TYPE=A (1), CLASS=IN+CacheFlush (0x8001), TTL=120s, RDLENGTH=4, RDATA=ipv4 */
    pkt[28] = 0x00; pkt[29] = 0x01;
    pkt[30] = 0x80; pkt[31] = 0x01;
    pkt[32] = 0x00; pkt[33] = 0x00; pkt[34] = 0x00; pkt[35] = 120;
    pkt[36] = 0x00; pkt[37] = 0x04;
    pkt[38] = (u8)(ipv4_net & 0xFF);
    pkt[39] = (u8)((ipv4_net >> 8) & 0xFF);
    pkt[40] = (u8)((ipv4_net >> 16) & 0xFF);
    pkt[41] = (u8)((ipv4_net >> 24) & 0xFF);

    struct sockaddr_in dst;
    zero_mem(&dst, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons_u16(5353);
    /* 224.0.0.251 in network byte order = 0xFB0000E0 */
    dst.sin_addr = 0xFB0000E0U;
    sys6(SYS_sendto, (u64)fd, (u64)pkt, sizeof(pkt), 0, (u64)&dst, sizeof(dst));
}

static int open_udp_socket(u16 port, int join_mdns) {
    int fd = (int)sys3(SYS_socket, AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    sys5(SYS_setsockopt, (u64)fd, SOL_SOCKET, SO_REUSEADDR, (u64)&one, sizeof(one));
    sys5(SYS_setsockopt, (u64)fd, SOL_SOCKET, SO_REUSEPORT, (u64)&one, sizeof(one));
    sys5(SYS_setsockopt, (u64)fd, SOL_SOCKET, SO_BROADCAST, (u64)&one, sizeof(one));

    struct sockaddr_in addr;
    zero_mem(&addr, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons_u16(port);
    addr.sin_addr = 0; /* INADDR_ANY */
    if (sys3(SYS_bind, (u64)fd, (u64)&addr, sizeof(addr)) < 0) {
        sys1(SYS_close, (u64)fd);
        return -1;
    }
    if (join_mdns) {
        struct ip_mreq mreq;
        mreq.imr_multiaddr = 0xFB0000E0U; /* 224.0.0.251 */
        mreq.imr_interface = 0;
        sys5(SYS_setsockopt, (u64)fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, (u64)&mreq, sizeof(mreq));
    }
    return fd;
}

__attribute__((noreturn, section(".text.entry")))
void _start(void) {
    for (;;) {
        int fd_disc = open_udp_socket(8766, 0);
        int fd_mdns = open_udp_socket(5353, 1);
        if (fd_disc < 0 && fd_mdns < 0) {
            struct timespec ts = { 2, 0 };
            sys2(SYS_nanosleep, (u64)&ts, 0);
            continue;
        }

        u8 buf[512];
        static const char pong[] = "FMR_PONG:Pixel8TV:8765";

        for (;;) {
            struct pollfd pfds[2];
            int nfds = 0;
            int idx_disc = -1, idx_mdns = -1;
            if (fd_disc >= 0) {
                idx_disc = nfds;
                pfds[nfds].fd = fd_disc;
                pfds[nfds].events = POLLIN;
                pfds[nfds].revents = 0;
                nfds++;
            }
            if (fd_mdns >= 0) {
                idx_mdns = nfds;
                pfds[nfds].fd = fd_mdns;
                pfds[nfds].events = POLLIN;
                pfds[nfds].revents = 0;
                nfds++;
            }

            s64 pr = sys5(SYS_ppoll, (u64)pfds, (u64)nfds, 0, 0, 8);
            if (pr <= 0) continue;

            if (idx_disc >= 0 && (pfds[idx_disc].revents & POLLIN)) {
                struct sockaddr_in src;
                u32 srclen = sizeof(src);
                s64 n = sys6(SYS_recvfrom, (u64)fd_disc, (u64)buf, sizeof(buf) - 1, 0, (u64)&src, (u64)&srclen);
                if (n >= 8 &&
                    buf[0] == 'F' && buf[1] == 'M' && buf[2] == 'R' && buf[3] == '_' &&
                    buf[4] == 'P' && buf[5] == 'I' && buf[6] == 'N' && buf[7] == 'G') {
                    sys6(SYS_sendto, (u64)fd_disc, (u64)pong, 22, 0, (u64)&src, srclen);
                }
            }

            if (idx_mdns >= 0 && (pfds[idx_mdns].revents & POLLIN)) {
                struct sockaddr_in src;
                u32 srclen = sizeof(src);
                s64 n = sys6(SYS_recvfrom, (u64)fd_mdns, (u64)buf, sizeof(buf), 0, (u64)&src, (u64)&srclen);
                if (n > 0 && is_pixel8tv_mdns_query(buf, (int)n)) {
                    u32 ip = get_local_ipv4(fd_mdns);
                    send_mdns_reply(fd_mdns, ip);
                }
            }
        }
    }
}
