// Which addresses are on this PC or in the home network. app/at_home.blood has the same for names of pages.
#pragma once
#include <stdint.h>

static int is_home4(uint32_t a) {
    return a >> 24 == 127 || a >> 24 == 10 || a >> 24 == 0 || a >> 20 == 0xAC1 || a >> 16 == 0xC0A8 || a >> 16 == 0xA9FE || a >> 22 == 0x191;
}

static int is_home(const struct sockaddr *a) {
    if (a->sa_family == AF_INET) return is_home4(ntohl(((const struct sockaddr_in *)a)->sin_addr.s_addr));
    if (a->sa_family != AF_INET6) return 0;
    const struct in6_addr *six = &((const struct sockaddr_in6 *)a)->sin6_addr;
    if (IN6_IS_ADDR_V4MAPPED(six)) return is_home4((uint32_t)six->s6_addr[12] << 24 | six->s6_addr[13] << 16 | six->s6_addr[14] << 8 | six->s6_addr[15]);
    return IN6_IS_ADDR_LOOPBACK(six) || IN6_IS_ADDR_UNSPECIFIED(six) || IN6_IS_ADDR_LINKLOCAL(six) || (six->s6_addr[0] & 0xFE) == 0xFC;
}
