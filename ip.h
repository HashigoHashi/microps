#ifndef IP_H
#define IP_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#include "net.h"

#define IP_VERSION_IPV4 4

#define IP_HDR_SIZE_MIN 20
#define IP_HDR_SIZE_MAX 60

#define IP_TOTAL_SIZE_MAX UINT16_MAX /* maximum value of uint16 */
/*
 * UINIT16_MAXはいくつなの？？
 * 65535
 */
#define IP_PAYLOAD_SIZE_MAX (IP_TOTAL_SIZE_MAX - IP_HDR_SIZE_MIN)

#define IP_ADDR_LEN 4
#define IP_ADDR_STR_LEN 16 /* "ddd.ddd.ddd.ddd\0" */

/*
 * Assigned Internet Protocol Numbers.
 *  - see https://www.iana.org/assignments/protocol-numbers/protocol-numbers.txt
 */
#define IP_PROTOCOL_ICMP  1
#define IP_PROTOCOL_TCP   6
#define IP_PROTOCOL_UDP  17

typedef uint32_t ip_addr_t;
/*
 * uint32_tってどういう型？？
 * 32ビットの符号なし整数型
 * u = unsigned
 * int = 整数
 * 32 = 32ビット
 * _t = type
 * uint32という型は存在しない
 */

struct ip_hdr {
    uint8_t vhl;       // バージョンとヘッダ長さ
    uint8_t tos;       // サービス種別
    uint16_t total;    // データグラム全長
    uint16_t id;       // 識別子
    uint16_t offset;   // フラグとフラグメント・オフセット
    uint8_t ttl;       // 生存期間
    uint8_t protocol;  // プロトコル番号
    uint16_t sum;      // ヘッダチェックサム
    ip_addr_t src;     // 送信元アドレス
    ip_addr_t dst;     // 宛先アドレス
};

/*
 * IPインターフェースの構造体
 */
struct ip_iface {
    struct net_iface iface;
    /*
     * ip_ifaceはnet_ifaceを「継承」しているかたちになっている。
     * ip_iface型のポインタをnet_iface型のポインタへキャストしてあげるとnet_ifaceの要素へのアクセスができる。
     */
    struct ip_iface *next;
    ip_addr_t unicast; // 1台の機器を識別するためのアドレス。例：192.168.1.10
    ip_addr_t netmask; // どこまでがネットワーク部か、どこからがホスト部かを示す。例：255.255.255.0
    ip_addr_t broadcast; // ネットワーク上のすべてのアドレス宛を示すアドレス。例：192.168.1.255
};

typedef void (*ip_protocol_handler_t)
    (const struct ip_hdr *iphdr, const uint8_t *data, size_t len, struct ip_iface *iface);

extern const ip_addr_t IP_ADDR_ANY;
extern const ip_addr_t IP_ADDR_BROADCAST;

extern int
ip_addr_pton(const char *p, ip_addr_t *n);
extern char *
ip_addr_ntop(ip_addr_t n, char *p, size_t size);

extern struct ip_iface *
ip_iface_alloc(const char *addr, const char *netmask);
extern int
ip_iface_register(struct net_device *dev, struct ip_iface *iface);
extern struct ip_iface *
ip_iface_select(ip_addr_t addr);

extern int
ip_protocol_register(uint8_t protocol, ip_protocol_handler_t handler);

extern ssize_t
ip_output(uint8_t protocol, const uint8_t *data, size_t len, ip_addr_t src, ip_addr_t dst);

extern int
ip_init(void);

#endif
