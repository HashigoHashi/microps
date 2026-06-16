#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <errno.h>
#include <unistd.h>

#include "util.h"
#include "net.h"
#include "driver/loopback.h"
#include "ip.h"

#include "test.h"

static volatile sig_atomic_t terminate;
/*
 * これはなんの型？？
 * 型名はsig_atomic_t、変数名はterminate。sig_atomic_tは実体はただのintで、signal.hで定義されている。typedef int sig_atomic_t;
 * 
 */

static void
on_signal(int signum)
{
    (void)signum;
    terminate = 1;
}

static int
setup(void)
{
    struct sigaction sa = {0}; // cではよくあるすべてのメンバを0にして初期化。
    struct net_device *dev;
    struct ip_iface *iface;
    /* *ってデリファレンスというのがあるよね。宣言時はどういう意味？？
     * スタック上にifaceというラベルは用意したけど、ヒープ上にはip_iface用のメモリはまだ確保はできていない
     * スタック上にifaceというラベルがあるのでもちろん「&ifaceでラベルのアドレス」は存在している
     * 「ifaceだとヒープ上にあるip_iface用のアドレス」を示し、*ifaceでデリファレンスできる。
     */
    sa.sa_handler = on_signal;
    if (sigaction(SIGINT, &sa, NULL) == -1) {
        errorf("sigaction() %s", strerror(errno));
        return -1;
    }
    infof("setup protocol stack...");
    if (net_init() == -1) {
        errorf("net_init() failure");
        return -1;
    }
    dev = loopback_init();
    if (!dev) {
        errorf("loopback_init() failure");
        return -1;
    }
    iface = ip_iface_alloc(LOOPBACK_IP_ADDR, LOOPBACK_NETMASK);
    if (!iface) {
        errorf("ip_iface_alloc() failure");
        return -1;
    }
    if (ip_iface_register(dev, iface) == -1) { // deviceにIPアドレスをセットする
        errorf("ip_iface_register() failure");
        return -1;
    }
    if (net_run() == -1) {
        errorf("net_run() failure");
        return -1;
    }
    return 0;
}

static int
cleanup(void)
{
    infof("cleanup protocol stack...");
    if (net_shutdown() == -1) {
        errorf("net_shutdown() failure");
        return -1;
    }
    return 0;
}

static int
app_main(void)
{
    ip_addr_t src, dst;
    size_t offset = IP_HDR_SIZE_MIN;

    ip_addr_pton(LOOPBACK_IP_ADDR, &src);
    /*
     * &srcは変じゃない？？ip_addr_ptonでは(ip_addr_t *)型を求めている。これはip_addr_tを配置するヒープの先頭アドレスをわたさないといけないのに、
     * &srcでは変数srcのスタック上のアドレスになっているとおもう。
     * まず勘違いをしているが、(〜 *)は実データのアドレスを示すだけで、どこに保持しているかまでは指定していない。
     * ip_addr_t src;だったら、実データはスタック上に。そのアドレスは&src
     * static ip_addr_t src;だったら、実データは静的領域。そのアドレスは&src
     * ip_addr_t *src = malloc(sizeof(ip_addr_t));だったら、実データはヒープ領域。そのアドレスはsrc
     */
    /*
     * LOOPBACK_IP_ADDRって変じゃない？？これに関してはアドレスじゃないよ。
     * Ｃには「引数に配列を渡すと配列の先頭アドレスに変換される」というルールがある。
     * LOOPBACK_IP_ADDRはただ文字列だが、文字列は配列であり、['1','2','7','.','0','.','0','.','1','\0']と同義である。 
     */
    dst = src;
    debugf("press Ctrl+C TO terminate");
    while (!terminate) {
        if (ip_output(1, test_data + offset, sizeof(test_data) - offset, src, dst) == -1) {
            /*
             * test_data + offsetってどういうことなの？？test_dataはuint8_tの配列にsize_tを足すっていうのが理解できない
             * test_dataは式の中で&test_data[0]に変換され、offset = 20だから&test_data[20]になる。
             * つまりip_outputは&test_data[20]以降のデータをほしがっているということ。
             */
            errorf("ip_output() failure");
            break;
        }
        sleep(1);
    }
    debugf("terminate");
    return 0;
}

int
main(void)
{
    int ret;

    if (setup() == -1) {
        errorf("setup() failure");
        return -1;
    }
    ret = app_main();
    if (cleanup() == -1) {
        errorf("cleanup() failure");
        return -1;
    }
    return ret;
}
