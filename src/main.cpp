#include "server.h"
#include "commands.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <string>

static Server *g_server = nullptr;

static void handle_signal(int sig) {
    (void)sig;
    printf("\n[minired] shutting down\n");
    if (g_server)
        g_server->running = false;
}

static void print_usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s --port <port> [--data <path>]\n"
        "\n"
        "  --port <n>     TCP port to listen on (default: 6380)\n"
        "  --data <path>  Snapshot file path, e.g. ./dump.rdb\n"
        "                 If omitted, persistence is disabled.\n"
        "\n"
        "Example:\n"
        "  %s --port 6380 --data ./dump.rdb\n",
        prog, prog);
}

int main(int argc, char **argv) {
    int         port     = 6380;
    std::string rdb_path;   // empty = no persistence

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
        } else if (strcmp(argv[i], "--data") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "[minired] --data requires an argument\n");
                return 1;
            }
            rdb_path = argv[++i];
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "[minired] unknown argument: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    signal(SIGINT,  handle_signal);
    signal(SIGTERM, handle_signal);

    Server server(port, rdb_path);
    g_server = &server;

    // Wire the server instance so SAVE/BGSAVE handlers can call do_save/do_bgsave.
    cmd_set_server(&server);

    if (!server.init())
        return 1;

    server.run();
    printf("[minired] goodbye\n");
    return 0;
}
