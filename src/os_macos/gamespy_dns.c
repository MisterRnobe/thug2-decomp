#include <dispatch/dispatch.h>
#include <netdb.h>
#include <stdlib.h>
#include <string.h>

#include "common/gsPlatformUtil.h"

struct GSIResolveHostnameInfo {
    dispatch_group_t group;
    unsigned int ip;
    char hostname[];
};

static void resolve(void *context)
{
    GSIResolveHostnameHandle lookup = context;
    struct addrinfo hints = {0};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *addresses = NULL;
    if (getaddrinfo(lookup->hostname, NULL, &hints, &addresses) == 0) {
        const struct sockaddr_in *address = (const struct sockaddr_in *)addresses->ai_addr;
        if (address->sin_addr.s_addr != GSI_STILL_RESOLVING_HOSTNAME)
            lookup->ip = address->sin_addr.s_addr;
        freeaddrinfo(addresses);
    }
}

static void dispose(void *context)
{
    GSIResolveHostnameHandle lookup = context;
    dispatch_release(lookup->group);
    free(lookup);
}

int gsiStartResolvingHostname(const char *hostname, GSIResolveHostnameHandle *handle)
{
    *handle = NULL;
    size_t bytes = strlen(hostname) + 1;
    GSIResolveHostnameHandle lookup = malloc(sizeof(*lookup) + bytes);
    if (!lookup)
        return -1;
    memcpy(lookup->hostname, hostname, bytes);
    lookup->ip = GSI_ERROR_RESOLVING_HOSTNAME;
    lookup->group = dispatch_group_create();
    dispatch_group_async_f(lookup->group, dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), lookup, resolve);
    *handle = lookup;
    return 0;
}

void gsiCancelResolvingHostname(GSIResolveHostnameHandle lookup)
{
    // The caller relinquishes the handle immediately. The worker may still be inside getaddrinfo.
    dispatch_group_notify_f(lookup->group, dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), lookup, dispose);
}

unsigned int gsiGetResolvedIP(GSIResolveHostnameHandle lookup)
{
    if (dispatch_group_wait(lookup->group, DISPATCH_TIME_NOW) != 0)
        return GSI_STILL_RESOLVING_HOSTNAME;
    unsigned int ip = lookup->ip;
    dispose(lookup);
    return ip;
}
