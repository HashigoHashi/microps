#include <stdio.h>
#include <stddef.h>
#include <stdint.h>

#include "util.h"
#include "net.h"

#define LOOPBACK_MTU UINT16_MAX /* Maximum size of IP datagram */

static int
loopback_output(struct net_device *dev, uint16_t type, const uint8_t *data, size_t len, const void *dst)
{
    debugf("dev=%s, type=0x%04x, len=%zu", dev->name, type, len);
    debugdump(data, len);
    return net_input(type, data, len, dev);
}

// net_device_opsをオーバーライドしている。
static struct net_device_ops loopback_ops = {
// .outputとすることでnet_device_opsのメンバを上書きしている。.がないとただの変数への代入のようになる。
    .output = loopback_output,
};

// 返り値はnet_deviceへのポインタという意味の*
struct net_device *
loopback_init(void)
{
    struct net_device *dev;

    dev = net_device_alloc();
    if (!dev) {
        errorf("net_device_alloc() failure");
        return NULL;
    }
    dev->type = NET_DEVICE_TYPE_LOOPBACK;
    dev->mtu = LOOPBACK_MTU;
    dev->flags = NET_DEVICE_FLAG_LOOPBACK;
    dev->hlen = 0; /* non header */
    dev->alen = 0; /* non address */
    dev->ops = &loopback_ops; // アドレスの実体は「&変数名」で表現します
    if (net_device_register(dev) == -1) {
        errorf("net_device_register(dev) == -1");
        return NULL;
    }
    infof("success, dev=%s", dev->name);
    return dev;
}
