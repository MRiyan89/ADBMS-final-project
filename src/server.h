#pragma once

#include "sds.h"
#include "store.h"
#include "resp.h"
#include "commands.h"

#include <unordered_map>
#include <cstdint>
#include <string>
#ifdef _WIN32
#include <cstdint>
#include <sys/types.h>
#define EPOLLIN 0x001
#define EPOLLPRI 0x002
#define EPOLLOUT 0x004
#define EPOLLERR 0x008
#define EPOLLHUP 0x010
#define EPOLLRDHUP 0x2000
#define EPOLL_CTL_ADD 1
#define EPOLL_CTL_DEL 2
#define EPOLL_CTL_MOD 3
typedef union epoll_data {
    void *ptr;
    int fd;
    uint32_t u32;
    uint64_t u64;
} epoll_data_t;
struct epoll_event {
    uint32_t events;
    epoll_data_t data;
};
#else
#include <sys/epoll.h>
#endif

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
    explicit Server(int port, std::string rdb_path = "");
    ~Server();
    bool init();
    void run();
    bool running = true;

    // Exposed so SAVE/BGSAVE command handlers can call them.
    // Returns true on success.
    bool do_save();    // synchronous: blocks until child exits
    bool do_bgsave();  // asynchronous: forks, returns immediately

    // Called from SIGCHLD handler to reap the bgsave child.
    void reap_child();

    Store       store;
    std::string rdb_path;   // "" = no persistence
    pid_t       bgsave_pid = -1;  // -1 = no bgsave in progress

private:
    int port;
    int listen_fd = -1;
    int epoll_fd  = -1;
    std::unordered_map<int, Client *> clients;
    static const int MAX_EVENTS = 256;
    void watch        (int fd, uint32_t events, void *data);
    void unwatch      (int fd);
    void update_events(Client *c);
    void handle_accept ();
    void handle_readable(Client *c);
    void handle_writable(Client *c);
    void close_client  (Client *c);
    void dispatch      (Client *c, const RespVal &cmd);
};
