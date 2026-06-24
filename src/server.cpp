#include "server.h"
#include "rdb.h"

#include <cstdio>
#include <cstring>
#include <cctype>

#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static const size_t RECV_CHUNK = 64 * 1024;

static bool set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) return false;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1;
}

Server::Server(int port, std::string rdb_path)
    : rdb_path(std::move(rdb_path)), port(port) {}

Server::~Server() {
    for (auto &pair : clients) {
        close(pair.second->fd);
        delete pair.second;
    }
    if (listen_fd >= 0) close(listen_fd);
    if (epoll_fd  >= 0) close(epoll_fd);
}

bool Server::init() {
    listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd == -1) { perror("[minired] socket"); return false; }
    int yes = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    if (!set_nonblocking(listen_fd)) {
        perror("[minired] set_nonblocking"); return false;
    }
    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(static_cast<uint16_t>(port));
    if (bind(listen_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1) {
        perror("[minired] bind"); return false;
    }
    if (listen(listen_fd, 128) == -1) {
        perror("[minired] listen"); return false;
    }
    epoll_fd = epoll_create1(0);
    if (epoll_fd == -1) { perror("[minired] epoll_create1"); return false; }
    watch(listen_fd, EPOLLIN, nullptr);
    signal(SIGPIPE, SIG_IGN);

    // Load snapshot if a path was given and the file exists.
    if (!rdb_path.empty()) {
        printf("[minired] loading snapshot from %s\n", rdb_path.c_str());
        if (rdb_load(store, rdb_path)) {
            printf("[minired] snapshot loaded (%zu keys)\n", store.size());
        } else {
            printf("[minired] no snapshot found — starting empty\n");
        }
    }

    printf("[minired] starting on port %d\n", port);
    printf("[minired] event loop ready\n");
    return true;
}

// ── Persistence helpers ───────────────────────────────────────────────────────

bool Server::do_save() {
    if (rdb_path.empty()) return false;
    // Synchronous: fork, write, wait.
    pid_t pid = fork();
    if (pid < 0) { perror("[rdb] fork"); return false; }
    if (pid == 0) {
        // Child: write snapshot then exit.
        bool ok = rdb_save(store, rdb_path);
        _exit(ok ? 0 : 1);
    }
    // Parent: wait for child.
    int status = 0;
    while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {}
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool Server::do_bgsave() {
    if (rdb_path.empty()) return false;
    if (bgsave_pid != -1) return false;   // already one running
    pid_t pid = fork();
    if (pid < 0) { perror("[rdb] fork"); return false; }
    if (pid == 0) {
        bool ok = rdb_save(store, rdb_path);
        _exit(ok ? 0 : 1);
    }
    bgsave_pid = pid;
    printf("[rdb] BGSAVE started (pid %d)\n", (int)pid);
    return true;
}

void Server::reap_child() {
    // Non-blocking wait for any child (only bgsave forks children).
    int status = 0;
    pid_t pid = waitpid(-1, &status, WNOHANG);
    if (pid > 0 && pid == bgsave_pid) {
        if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
            printf("[rdb] BGSAVE completed (pid %d)\n", (int)pid);
        else
            fprintf(stderr, "[rdb] BGSAVE failed (pid %d)\n", (int)pid);
        bgsave_pid = -1;
    }
}

// ── epoll helpers ─────────────────────────────────────────────────────────────

void Server::watch(int fd, uint32_t events, void *data) {
    epoll_event ev{};
    ev.events   = events;
    ev.data.ptr = data;
    if (epoll_ctl(epoll_fd, EPOLL_CTL_MOD, fd, &ev) == -1)
        epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &ev);
}

void Server::unwatch(int fd) {
    epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, nullptr);
}

void Server::update_events(Client *c) {
    uint32_t events = EPOLLIN;
    if (!c->write_buf.empty()) events |= EPOLLOUT;
    watch(c->fd, events, c);
}

// ── Client lifecycle ──────────────────────────────────────────────────────────

void Server::handle_accept() {
    for (;;) {
        sockaddr_in addr{};
        socklen_t   addrlen = sizeof(addr);
        int cfd = accept(listen_fd, reinterpret_cast<sockaddr*>(&addr), &addrlen);
        if (cfd == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            perror("[minired] accept");
            break;
        }
        if (!set_nonblocking(cfd)) { close(cfd); continue; }
        Client *c    = new Client(cfd);
        clients[cfd] = c;
        watch(cfd, EPOLLIN, c);
        char ipbuf[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &addr.sin_addr, ipbuf, sizeof(ipbuf));
        printf("[minired] client connected %s:%d (fd %d)\n",
               ipbuf, ntohs(addr.sin_port), cfd);
    }
}

void Server::handle_readable(Client *c) {
    for (;;) {
        char    tmp[RECV_CHUNK];
        ssize_t n = recv(c->fd, tmp, sizeof(tmp), 0);
        if (n > 0) {
            c->read_buf.append(tmp, static_cast<size_t>(n));
        } else if (n == 0) {
            close_client(c); return;
        } else {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            close_client(c); return;
        }
    }
    size_t pos = 0;
    while (pos < c->read_buf.len()) {
        RespVal cmd;
        int used = resp_parse(c->read_buf.data() + pos, c->read_buf.len() - pos, cmd);
        if (used < 0) {
            resp_write_error(c->write_buf, "ERR protocol error");
            c->close_after_write = true;
            break;
        }
        if (used == 0) break;
        pos += static_cast<size_t>(used);
        dispatch(c, cmd);
        if (c->close_after_write) break;
    }
    if (pos > 0) c->read_buf.consume(pos);
    update_events(c);
}

void Server::handle_writable(Client *c) {
    while (!c->write_buf.empty()) {
        ssize_t n = send(c->fd, c->write_buf.data(), c->write_buf.len(), 0);
        if (n > 0) {
            c->write_buf.consume(static_cast<size_t>(n));
        } else if (n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            break;
        } else {
            close_client(c); return;
        }
    }
    if (c->write_buf.empty() && c->close_after_write) {
        close_client(c); return;
    }
    update_events(c);
}

void Server::close_client(Client *c) {
    unwatch(c->fd);
    close(c->fd);
    clients.erase(c->fd);
    delete c;
}

// ── Command dispatch ──────────────────────────────────────────────────────────

void Server::dispatch(Client *c, const RespVal &cmd) {
    if (cmd.type != RespType::Array || cmd.children.empty()) {
        resp_write_error(c->write_buf, "ERR invalid request format");
        return;
    }
    for (const auto &arg : cmd.children) {
        if (arg.type != RespType::BulkString) {
            resp_write_error(c->write_buf, "ERR expected bulk string arguments");
            return;
        }
    }

    const Sds &name = cmd.children[0].str;
    const Command *command = cmd_lookup(name.data(), name.len());

    if (!command) {
        Sds upper = name.copy();
        for (size_t i = 0; i < upper.len(); i++)
            upper[i] = static_cast<char>(toupper(static_cast<unsigned char>(upper[i])));
        Sds errmsg;
        errmsg.append("ERR unknown command '");
        errmsg.append(upper.data(), upper.len());
        errmsg.append("'");
        resp_write_error(c->write_buf, errmsg.data(), errmsg.len());
        return;
    }

    int argc = static_cast<int>(cmd.children.size());
    if (argc < command->min_args ||
        (command->max_args != -1 && argc > command->max_args)) {
        Sds errmsg;
        errmsg.append("ERR wrong number of arguments for '");
        errmsg.append(command->name);
        errmsg.append("' command");
        resp_write_error(c->write_buf, errmsg.data(), errmsg.len());
        return;
    }

    bool should_close = command->fn(store, cmd.children, c->write_buf);
    if (should_close)
        c->close_after_write = true;
}

// ── Event loop ────────────────────────────────────────────────────────────────

// Global pointer so the SIGCHLD handler can reach the server instance.
static Server *g_server_for_sigchld = nullptr;

static void sigchld_handler(int) {
    if (g_server_for_sigchld)
        g_server_for_sigchld->reap_child();
}

void Server::run() {
    // Install SIGCHLD handler so bgsave children are reaped without zombies.
    g_server_for_sigchld = this;
    struct sigaction sa{};
    sa.sa_handler = sigchld_handler;
    sa.sa_flags   = SA_RESTART | SA_NOCLDSTOP;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGCHLD, &sa, nullptr);

    epoll_event events[MAX_EVENTS];
    while (running) {
        int n = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
        if (n == -1) {
            if (errno == EINTR) continue;   // interrupted by SIGCHLD — normal
            perror("[minired] epoll_wait");
            break;
        }
        for (int i = 0; i < n; i++) {
            Client   *c      = static_cast<Client*>(events[i].data.ptr);
            uint32_t  evmask = events[i].events;
            if (c == nullptr) { handle_accept(); continue; }
            if (evmask & (EPOLLERR | EPOLLHUP)) { close_client(c); continue; }
            int fd = c->fd;
            if (evmask & EPOLLIN)  handle_readable(c);
            if (clients.count(fd) && (evmask & EPOLLOUT)) handle_writable(clients[fd]);
        }
    }
}
