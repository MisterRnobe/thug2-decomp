#include <arpa/inet.h>
#include <unistd.h>

#include "common/gsPlatformUtil.h"

int main(void)
{
    // Cancel with workers both pending and already finished. This was the menu crash path.
    for (int i = 0; i < 128; ++i) {
        GSIResolveHostnameHandle lookup;
        if (gsiStartResolvingHostname("127.0.0.1", &lookup) != 0)
            return 1;
        if (i % 2)
            usleep(1000);
        gsiCancelResolvingHostname(lookup);
    }

    GSIResolveHostnameHandle lookup;
    if (gsiStartResolvingHostname("127.0.0.1", &lookup) != 0)
        return 1;
    unsigned int ip;
    while ((ip = gsiGetResolvedIP(lookup)) == GSI_STILL_RESOLVING_HOSTNAME)
        usleep(1000);
    return ip != htonl(INADDR_LOOPBACK);
}
