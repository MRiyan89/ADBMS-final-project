#pragma once

#include "sds.h"
#include "store.h"
#include "resp.h"
#include "commands.h"

#include <unordered_map>
#include <cstdint>
#include <sys/epoll.h>

struct Client {
    int fd;
    Sds read_buf;
    Sds write_buf;
    bool close_after_write = false;
    explicit Client(int fd) : fd(fd), read_buf(4096), write_buf(256) {}
    Client(Client &&) = default;
    Client &operator=(Client &&) = default;
    Client(const Client &) = delete;
    Client &operator=(const Client &) = delete;
};

class Server {
public:
    explicit Server(int port);
    ~Server();
    bool init();
    void run();
    bool running = true;

private:
    int port;
    int listen_fd = -1;
    int epoll_fd = -1;
    Store store;
    std::unordered_map<int, Client *> clients;
    static const int MAX_EVENTS = 256;
    void watch (int fd, uint32_t events, void *data);
    void unwatch (int fd);
    void update_events(Client *c);
    void handle_accept ();
    void handle_readable(Client *c);
    void handle_writable(Client *c);
    void close_client (Client *c);
    void dispatch(Client *c, const RespVal &cmd);
};
