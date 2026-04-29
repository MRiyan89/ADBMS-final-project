#include "server.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>

static Server *g_server = nullptr;

static void handle_signal(int sig) {
    (void)sig;
    printf("\n[minired] shutting down\n");
    if (g_server)
        g_server->running = false;
}

static void print_usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s --port <port>\n"
        "\n"
        "  --port <n>   TCP port to listen on (default: 6380)\n"
        "\n"
        "Example:\n"
        "  %s --port 6380\n",
        prog, prog);
}

int main(int argc, char **argv) {
    int port = 6380;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--port") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "[minired] --port requires an argument\n");
                return 1;
            }
            port = atoi(argv[++i]);
            if (port <= 0 || port > 65535) {
                fprintf(stderr, "[minired] invalid port: %s\n", argv[i]);
                return 1;
            }
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
    }
    signal(SIGINT,  handle_signal);
    signal(SIGTERM, handle_signal);
    Server server(port);
    g_server = &server;
    if (!server.init())
        return 1;
    server.run();
    printf("[minired] goodbye\n");
    return 0;
}
