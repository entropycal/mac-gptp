/* SPDX-License-Identifier: MIT */
#include "chrony-client.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <errno.h>
#include <fcntl.h>

#define SOCK_MAGIC 0x534f434b

struct sock_sample {
    struct timeval tv;
    double offset;
    int pulse;
    int leap;
    int _pad;
    int magic;
};

struct chrony_client {
    int sock_fd;
    char remote_path[sizeof(((struct sockaddr_un *)0)->sun_path)];
};

chrony_client_t *chrony_client_create(const char *remote_path) {
    if (remote_path == NULL) {
        errno = EINVAL;
        return NULL;
    }
    if (strlen(remote_path) >= sizeof(((struct chrony_client *)0)->remote_path)) {
        fprintf(stderr, "Remote chrony socket path is too long (maximum %zu bytes)\n",
                sizeof(((struct chrony_client *)0)->remote_path) - 1);
        errno = ENAMETOOLONG;
        return NULL;
    }

    chrony_client_t *client = malloc(sizeof(chrony_client_t));
    if (client == NULL) {
        return NULL;
    }
    strcpy(client->remote_path, remote_path);

    /* The socket stays unbound: chrony never replies and ignores the sender's
     * address. */
    client->sock_fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (client->sock_fd < 0) {
        perror("socket");
        free(client);
        return NULL;
    }
    int flags = fcntl(client->sock_fd, F_GETFL);
    if (flags < 0 || fcntl(client->sock_fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        perror("fcntl(O_NONBLOCK)");
        close(client->sock_fd);
        free(client);
        return NULL;
    }

    return client;
}

static int send_sock_sample(chrony_client_t *client, const struct timeval *tv, double offset, int leap) {
    if (client == NULL || client->sock_fd < 0 || tv == NULL) {
        return -1;
    }
    
    struct sock_sample sample;
    memset(&sample, 0, sizeof(sample));
    sample.tv = *tv;
    sample.offset = offset;
    sample.pulse = 0;
    sample.leap = leap;
    sample.magic = SOCK_MAGIC;
    
    struct sockaddr_un remote_addr;
    memset(&remote_addr, 0, sizeof(remote_addr));
    remote_addr.sun_family = AF_UNIX;
    strcpy(remote_addr.sun_path, client->remote_path);
    
    ssize_t sent = sendto(client->sock_fd, &sample, sizeof(sample), 0,
                         (struct sockaddr *)&remote_addr, sizeof(remote_addr));
    if (sent < 0) {
        return -1;
    }
    
    return 0;
}

int chrony_client_send_sample(chrony_client_t *client, const struct timeval *tv, double offset, int leap) {
    /* A complete sample: chrony adds the offset to the system time to get
     * the true time, so the caller passes true minus system */
    return send_sock_sample(client, tv, offset, leap);
}

const char *chrony_client_remote_path(chrony_client_t *client) {
    return client ? client->remote_path : NULL;
}

void chrony_client_destroy(chrony_client_t *client) {
    if (client == NULL) {
        return;
    }

    close(client->sock_fd);
    free(client);
}
