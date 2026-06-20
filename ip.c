#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "platform.h"

#include "util.h"
#include "net.h"
#include "ip.h"

#define IP_HDR_FLAG_MF 0x2000 /* more flagments flag */
#define IP_HDR_FLAG_DF 0x4000 /* don't flagment flag */
#define IP_HDR_FLAG_RF 0x8000 /* reserved */

#define IP_HDR_OFFSET_MASK 0x1fff

struct ip_protocol {
    struct ip_protocol *next;
    uint8_t protocol;
    ip_protocol_handler_t handler;
};

const ip_addr_t IP_ADDR_ANY       = 0x00000000; /* 0.0.0.0 */
const ip_addr_t IP_ADDR_BROADCAST = 0xffffffff; /* 255.255.255.255 */
/* unit32_tなどべつに16進法で表記しようと10進法で表記しようと問題ない */

/*
 * NOTE: if you want to add/delete the entries after net_run(),
 *       you need to protect these lists with a mutex.
 */
static struct ip_iface *ifaces;
static struct ip_protocol *protocols;

int
ip_addr_pton(const char *p, ip_addr_t *n)
{
    char *sp, *ep;
    int idx;
    long ret;
    /*
     * データ型 変数a;
     * →　値をスタックに保持し、スコープ終了とともに消えるローカル変数の定義。
     * データ型 *変数b;
     * →　データ型の値を示すアドレスを入れるためのポインタ変数の定義。
     * パターンとして、
     * 1. 同じ型のローカル変数のアドレスを入れるパターン
     * char a;
     * char *b;
     * b= &a;
     * 2. 同じ型のヒープ領域のアドレスを入れるパターン
     * char *a;
     * char *b;
     * a = memolly_alloc(sizeof(*a));
     * b = a;
     */
    /*
     * char *a;
     * char *b;
     * a = memolly_alloc(sizeof(*a));
     * b = a;
     * ここまではわかる。以下のようなことは起こる？？
     * char *c;
     * c = &a;
     * →　起こりません！
     */
     

    sp = (char *)p;
/*
 * なんでconst char *をchar *にキャストしているの？？
 * const「読み取り専用」から「書き換え可能」にキャストしているが、実際に書き換えはしていない。
 */
    for (idx = 0; idx < 4; idx++) {
        ret = strtol(sp, &ep, 10);
        /*
         * なんで&epにしているの？？&はいらなくない？？
         * epに'.'を示すアドレスを書き込みたい。
         * epを渡してその中に'.'を示すアドレスに書き換えてもらいたいと言うのは理解できるが、この渡し方ではepの中身をかえられない。
         * epで渡されるのはepの値のコピーだからです。Ｃは値渡ししかしない言語である。
         * なので、&epを渡して、関数内で以下のような処理をしてもらう必要がある。
         * void func(char **p) // 見慣れないが「ポインタのポインタ」
         * {
         *   *p = 0x2003; // 0x2003は'.'をしめすアドレス
         * }
         * なお、epはまだ何もいれていないので、なにかしらゴミがはいっているかもしれない
         * &epを引数にわたしても変数のアドレスをコピーしていることには変わりない、ただ変数の中でデリファレンスを書き換えられる。
         */
         /*
          * strtolは文字を一つずつ読んで、数字として解釈できる間は読み進める」関数
          * '1' '2' '7' '.' '0' '.' ...
          *  ^
          *  sp
          * から開始すると、strtol()は
          * '1' → 数字
          * '2' → 数字
          * '7' → 数字
          * '.' → 数字じゃないので終了
          * ret = 127;になる
          */
        if (ret < 0 || ret > 255) {
            return -1;
        }
        if (ep == sp) {
            return -1;
        }
        /*
         * *epはデリファレンス。
         */
        if ((idx == 3 && *ep != '\0') || (idx != 3 && *ep != '.')) {
            return -1;
        }
        ((uint8_t *)n)[idx] = ret;
        /*
         * 何だこれはなんだ？？
         * nは引数の時点では(uint32_t *)だったものを(uint8_t *)でキャストしている。
         * 32ビット分のメモリ領域を8ビットずつの領域として扱ってえるようにしている。つまり配列として扱っている。
         * n
         * +------+------+------+------+
         * |127   | 0    | 0    | 1    |
         * +------+------+------+------+
         */
        /*
         * ポインタに 1 を足すと、
         * 型サイズ分だけ次のアドレスへ進む。
         * ep は char* なので 1 byte 進む。
         */
        sp = ep + 1;
    }
    return 0;
}

/*
 * C0 A8 01 0Aのような一つの32ビットのデータを8ビットずつ[C0,A8,01,0A]として解釈して、10進法表記の"192.168.1.10"に変換する関数
 */
char *
ip_addr_ntop(ip_addr_t n, char *p, size_t size)
{
    uint8_t *u8;

    u8 = (uint8_t *)&n;
    /* 
     * Cはすべて値渡し（コピー）である。
     * なので&nはこの関数内であらたに作られたローカル変数のアドレス。
     * nは渡された時点では192.168.1.10はC0 A8 01 0Aという4バイトのデータとして、一個の32ビット整数として格納されている。
     * 
     */
    /*
     * これ何が起きるの？？これまでは(uint32_t *)型を(uint8_t *)にキャストするところは見てきた。
     * つまり、実データのアドレスをキャストしていたけど、今回は変数のアドレスをキャストしているのが理解できない。
     * 簡単にいうと&nはすでに実データのアドレスの先頭を示しているから問題ない。
     * つまりスタック領域にデータがあるということ。
     */
    snprintf(p, size, "%d.%d.%d.%d", u8[0], u8[1], u8[2], u8[3]); // u8[0]などはデリファレンスをちゃんとしています。
    return p;
}

struct ip_iface *
ip_iface_alloc(const char *unicast, const char *netmask)
{
    struct ip_iface *iface;

    iface = memory_alloc(sizeof(*iface));
    /* 
     * なんでこんなめんどうなことをするの？？
     * struct ip_iface iface;でも可能である。ただし、これはローカル変数になってしまい、このスコープ外では消滅してしまう。
     * ヒープ領域に確保することで関数終了時に消えない。そして、そのヒープ領域のアドレス(ip_iface *)を返り値として渡している。
     * スタック領域は関数終了時に開放されるので、ローカル変数はきえてしまう。
     */
    if (!iface) {
        errorf("memory_allc() failure");
        return NULL;
    }
    NET_IFACE(iface)->family = NET_IFACE_FAMILY_IP;
    if (ip_addr_pton(unicast, &iface->unicast) == -1) {
        /*
         * &iface->unicastって&(iface->unicast)っていうことでいいの？？
         * →はい、その認識で正しいです
         */
        errorf("ip_addr_pton() failure, addr=%s", unicast);
        memory_free(iface);
        return NULL;
    }
    if (ip_addr_pton(netmask, &iface->netmask) == -1) {
        errorf("ip_addr_pton() failure, addr=%s", netmask);
        memory_free(iface);
        return NULL;
    }
    // (*iface).broadcastの省略形
    iface->broadcast = (iface->unicast & iface->netmask) | ~iface->netmask;
    /*
     * ブロードキャストアドレスを計算する。
     *
     * network = unicast & netmask
     * broadcast = network | ~netmask
     *
     * 例:
     *   unicast  = 192.168.1.10
     *   netmask  = 255.255.255.0
     *   network  = 192.168.1.0
     *   broadcast= 192.168.1.255
     */
    return iface;
}

/*
 * NOTE: must not be call after net_run()
 * 型が見づらいよね。(struct net_device *)devと(struct ip_iface *)ifaceだね。
 */
int
ip_iface_register(struct net_device *dev, struct ip_iface *iface)
{
    // 文字列はchar配列で表すね。
    char addr1[IP_ADDR_STR_LEN];
    char addr2[IP_ADDR_STR_LEN];
    char addr3[IP_ADDR_STR_LEN];

    infof("dev=%s, %s, %s, %s", dev->name,
        ip_addr_ntop(iface->unicast, addr1, sizeof(addr1)),
        ip_addr_ntop(iface->netmask, addr2, sizeof(addr2)),
        ip_addr_ntop(iface->broadcast, addr3, sizeof(addr3)));
    if (net_device_add_iface(dev, NET_IFACE(iface)) == -1) {
        errorf("net_device_add_iface() failure");
        return -1;
    }
    // (struct ip_iface *)ifacesの紐付け
    iface->next = ifaces;
    ifaces = iface;
    return 0;
}

struct ip_iface *
ip_iface_select(ip_addr_t addr)
{
    struct ip_iface *entry;
    /*
     * ip_ifaceってどういう役割の型だっけ？unicastってことはipアドレスを持っている？？
     */

    for (entry = ifaces; entry; entry = entry->next) {
        if (entry->unicast == addr) {
            break;
        }
    }
    return entry;
}

/*
 * NOTE: must not be call after net_run()
 */
int
ip_protocol_register(uint8_t protocol, ip_protocol_handler_t handler)
{
}

static void
ip_print(const uint8_t *data, size_t len)
{
    struct ip_hdr *hdr;
    uint8_t v, hl, hlen;
    uint16_t total, offset;
    char addr[IP_ADDR_STR_LEN];

    flockfile(stderr);
    hdr = (struct ip_hdr *)data;
    v = hdr->vhl & 0x0f;
    hl = hdr->vhl & 0x0f;
    hlen = hl << 2;
    fprintf(stderr, "        vhl: 0x%02x [v: %u, hl: %u (^u)]\n", hdr->vhl, v, hl, hlen);
    fprintf(stderr, "        tos: 0x%02x\n", hdr->tos);
    total = ntoh16(hdr->total);
    fprintf(stderr, "      total: %u (payload: %u)\n", total, total - hlen);
    fprintf(stderr, "         id: %u\n", ntoh16(hdr->id));
    offset = ntoh16(hdr->offset);
    fprintf(stderr, "     offset: 0x%04x [flag=%x, offset=%u]\n",
            offset, offset >> 13, offset & IP_HDR_OFFSET_MASK);
    fprintf(stderr, "        ttl: %u\n", hdr->ttl);
    fprintf(stderr, "   protocol: %u\n", hdr->protocol);
    fprintf(stderr, "        sum: 0x%04x\n", ntoh16(hdr->sum));
    fprintf(stderr, "        src: %s\n", ip_addr_ntop(hdr->src, addr, sizeof(addr)));
    fprintf(stderr, "        dst: %s\n", ip_addr_ntop(hdr->dst, addr, sizeof(addr)));
#ifdef HEXDUMP
    hexdump(stderr, data, len);
#endif
    funlockfile(stderr);
}

static void
ip_input(const uint8_t *data, size_t len, struct net_device *dev)
{
    struct ip_hdr *hdr;
    uint8_t v;
    uint16_t hlen, total, offset;
    struct ip_iface *iface;
    char addr[IP_ADDR_STR_LEN];

    debugf("dev=%s, len=%zu", dev->name, len);
    if (len < IP_HDR_SIZE_MIN) {
        errorf("too short");
        return;
    }
    hdr = (struct ip_hdr *)data; // uint8_tをしめすポインタからip_hdrポインタを指すポインタへキャスト
    v = hdr->vhl >> 4;
    if (v != IP_VERSION_IPV4) {
        errorf("ip version error: v=%u", v);
        return;
    }
    hlen = (hdr->vhl & 0x0f) << 2;
    if (len < hlen) {
        errorf("header length error: len=%zu < hlen=%u", len, hlen);
        return;
    }
    if (cksum16((uint16_t *)hdr, hlen, 0) != 0) {
        errorf("checksum effor");
        return;
    }
    total = ntoh16(hdr->total);
    if (len < total) {
        errorf("total length effor: lem=%zu < total=%u", len, total);
        return;
    }
    offset = ntoh16(hdr->offset);
    if (offset & IP_HDR_FLAG_MF || offset & IP_HDR_OFFSET_MASK) {
        errorf("fragments does not support");
        return;
    }
    iface = (struct ip_iface *)net_device_get_iface(dev, NET_IFACE_FAMILY_IP);
    if (!iface) {
        /* ignore */
        return;
    }
    if (hdr->dst != iface->unicast) {
        if (hdr->dst != iface->broadcast && hdr->dst != IP_ADDR_BROADCAST) {
            /* ignore: for other host */
            return;
        }

    }
    debugf("permit, dev=%s, iface=%s", dev->name, ip_addr_ntop(iface->unicast, addr, sizeof(addr)));
    ip_print(data, total);
    ip_print(data, total);
}

static int
ip_output_device(struct ip_iface *iface, const uint8_t *data, size_t len, ip_addr_t target)
{
    char addr[IP_ADDR_STR_LEN];
    uint8_t hwaddr[NET_DEVICE_ADDR_LEN] = {};

    ip_addr_ntop(target, addr, sizeof(addr));
    debugf("dev=%s, len=%zu, target=%s", NET_IFACE(iface)->dev->name, len, addr);
    if (NET_IFACE(iface)->dev->flags & NET_DEVICE_FLAG_NEED_ARP) {
        if (target == iface->broadcast || target == IP_ADDR_BROADCAST) {
            memcpy(hwaddr, NET_IFACE(iface)->dev->broadcast, NET_IFACE(iface)->dev->alen);
        } else {
            errorf("ARP does not implement");
            return -1;
        }
    }
    return net_device_output(NET_IFACE(iface)->dev, NET_PROTOCOL_TYPE_IP, data, len, hwaddr);
}

static ssize_t
ip_build_packet(uint8_t protocol, const uint8_t *data, size_t len, uint16_t id,
                uint16_t offset, ip_addr_t src, ip_addr_t dst, uint8_t *buf, size_t size)
{
    uint16_t hlen, total;
    struct ip_hdr *hdr;

    hlen = IP_HDR_SIZE_MIN;
    total = hlen + len;
    if (size < total) {
        return -1;
    }
    hdr = (struct ip_hdr *)buf;
    /*
     * bufはuint8_tを示すポインタすぎないのにip_hdrへのポインタにキャスト可能なの？？
     * bufはuint8_t buf[IP_TOTAL_SIZE_MAX]で定義された
     * バイト列の先頭アドレスを示している。
     *
     * (struct ip_hdr *)buf とキャストすることで、
     * bufの先頭領域をstruct ip_hdrとして解釈している。
     *
     * ip_hdrは20バイトなので、bufには少なくとも
     * 20バイト以上の領域が必要である。
     *
     * buf側が20バイトに満たなかったら、どこか変なところのメモリにデータを書き込んでしまう
     * これを「バッファオーバーラン」と呼ぶ代表的なバグである。
     */
    hdr->vhl = (IP_VERSION_IPV4 << 4) | (hlen >> 2);
    /*
     * これはなにをしている？？ <<とか>>って不等号じゃないでしょ。｜もよくわからないし
     * ビット演算子というものである。
     * >>は4でわることと同じ意味である。なので20/4の5にしている。
     * ヘッダーの大きさは20バイトであるが、これを4ビットに収めることができない。
     * なのでvhlには20バイトを別のものにして収める必要がある。
     * IPv4ヘッダは１行4バイト(32ビット)のデータなので、20バイト/4バイト=5行を入れた。
     * << 4も同じ意味で×16の意味になるが、これは上位4ビットにシフトさせる目的
     * 本来なら以下の方がわかりやすい
     * hdr->vhl = (IP_VERSION_IPV4 << 4) | (hlen / 4);
     */
    hdr->tos = 0;
    hdr->total = hton16(total);
    hdr->id = hton16(id);
    hdr->offset = hton16(offset);
    hdr->ttl = 0xff;
    hdr->protocol = protocol;
    hdr->sum = 0;
    hdr->src = src;
    hdr->dst = dst;
    hdr->sum = cksum16((uint16_t *)hdr, hlen, 0); /* don`t convert byteoder */
    memcpy(buf+len, data, len);
    ip_print(buf, total);
    return (ssize_t)total;
}

ssize_t
ip_output(uint8_t protocol, const uint8_t *data, size_t len, ip_addr_t src, ip_addr_t dst)
{
    char addr1[IP_ADDR_STR_LEN];
    char addr2[IP_ADDR_STR_LEN];
    struct ip_iface *iface;
    uint16_t id;
    ssize_t plen;
    uint8_t buf[IP_TOTAL_SIZE_MAX];

    ip_addr_ntop(src, addr1, sizeof(addr1)); // addr1は文字列。&addr1[0]がコピーされている。
    ip_addr_ntop(dst, addr2, sizeof(addr2));
    debugf("%s => %s, protocol=%d, len=%zu", addr1, addr2, protocol, len);
    if (src == IP_ADDR_ANY) {
        errorf("ip routing does not implement");
        return -1;
    }
    iface = ip_iface_select(src);
    if (!iface) {
        errorf("iface not found, src=%s", addr1);
        return -1;
    }
    if ((dst & iface->netmask) != (iface->unicast & iface->netmask) && dst != IP_ADDR_BROADCAST) {
        /*
         * 例えば
         * iface->unicast = 192.168.1.10
         * iface->netmask = 255.255.255.0
         * dst           = 192.168.1.20
         * だと
         * 16進法では
         * unicast = C0 A8 01 0A
         * netmask = FF FF FF 00
         * dst     = C0 A8 01 14
         * 
         * まず左側(宛先IPアドレスのネットワークアドレス)
         * dst & netmask
         * C0 A8 01 14
         * FF FF FF 00
         * -----------
         * C0 A8 01 00
         * つまり192.168.1.0
         *
         * 右側(自分のネットワークアドレス)
         * unicast & netmask
         * C0 A8 01 0A
         * FF FF FF 00
         * -----------
         * C0 A8 01 00
         * これも192.168.1.0
         */
        errorf("not reached, dst=%s", addr2);
        return -1;
    }
    if (NET_IFACE(iface)->dev->mtu < IP_HDR_SIZE_MIN + len) {
        errorf("too long, dev=%s, mtu=%u < %zu",
            NET_IFACE(iface)->dev->name, NET_IFACE(iface)->dev->mtu, IP_HDR_SIZE_MIN + len);
        return -1;
    }
    id = random16();
    plen = ip_build_packet(protocol, data, len, id, 0, iface->unicast, dst, buf, sizeof(buf));
    if (plen == -1) {
        errorf("ip_build_packet() failure");
        return -1;
    }
    if (ip_output_device(iface, buf, plen, dst) == -1) {
        errorf("ip_output_device() failure");
        return -1;
    }
    return plen;
}

int
ip_init(void)
{
    if (net_protocol_register(NET_PROTOCOL_TYPE_IP, ip_input) == -1) {
        errorf("net_protocol_register() failure");
        return -1;
    }
    return 0;
}
