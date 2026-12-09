#include "database.h"

#include <arpa/inet.h>
#include <cjson/cJSON.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace
{
constexpr int max_clients = 2;
using PollList = std::array<pollfd, 1 + max_clients>;

int parse_port(int argc, char *argv[])
{
    if (argc == 1)
    {
        return 10086;
    }
    if (argc != 3 || std::strcmp(argv[1], "-p") != 0)
    {
        std::fprintf(stderr, "用法：%s [-p 端口]\n", argv[0]);
        return -7;
    }
    char *end = nullptr;
    long port = std::strtol(argv[2], &end, 10);
    if (end == argv[2] || *end != '\0' || port < 1 || port > 65535)
    {
        std::fprintf(stderr, "端口无效：%s，请输入 1 到 65535 的整数\n", argv[2]);
        return -8;
    }
    return static_cast<int>(port);
}

int open_listener(int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
    {
        std::perror("socket");
        return -1;
    }
    int reuse = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0)
    {
        std::perror("setsockopt");
        close(fd);
        return -9;
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(port));
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0)
    {
        std::perror("bind");
        close(fd);
        return -2;
    }
    if (listen(fd, 13) < 0)
    {
        std::perror("listen");
        close(fd);
        return -3;
    }
    return fd;
}

bool parse_temperature_json(const char *text, TemperatureRecord &record)
{
    std::unique_ptr<cJSON, decltype(&cJSON_Delete)> root(
        cJSON_ParseWithOpts(text, nullptr, 1), &cJSON_Delete);
    if (!cJSON_IsObject(root.get()))
    {
        return false;
    }
    const auto *id = cJSON_GetObjectItemCaseSensitive(root.get(), "device_id");
    const auto *time = cJSON_GetObjectItemCaseSensitive(root.get(), "sample_time");
    const auto *temp = cJSON_GetObjectItemCaseSensitive(root.get(), "temperature");
    if (!cJSON_IsString(id) || !cJSON_IsString(time) || !cJSON_IsNumber(temp))
    {
        return false;
    }
    const auto id_size = std::strlen(id->valuestring);
    const auto time_size = std::strlen(time->valuestring);
    if (id_size == 0 || id_size >= sizeof(record.device_id) ||
        time_size == 0 || time_size >= sizeof(record.sample_time) ||
        !std::isfinite(temp->valuedouble))
    {
        return false;
    }
    std::memcpy(record.device_id, id->valuestring, id_size + 1);
    std::memcpy(record.sample_time, time->valuestring, time_size + 1);
    record.temperature = temp->valuedouble;
    return true;
}

void send_echo(int fd, char *buf, std::size_t length)
{
    for (std::size_t i = 0; i < length; ++i)
    {
        buf[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(buf[i])));
    }
    std::size_t sent = 0;
    while (sent < length)
    {
        ssize_t n = send(fd, buf + sent, length - sent, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR)
        {
            continue;
        }
        if (n <= 0)
        {
            if (n < 0)
            {
                std::perror("send");
            }
            break;
        }
        sent += static_cast<std::size_t>(n);
    }
    std::printf("[W1] 本次写入 %zu 字节，预期 %zu 字节\n", sent, length);
}

void handle_client(int fd, TemperatureDatabase &db)
{
    char buf[128]{};
    ssize_t n;
    do
    {
        n = read(fd, buf, sizeof(buf) - 1);
    } while (n < 0 && errno == EINTR);
    if (n < 0)
    {
        std::perror("read");
        return;
    }
    if (n == 0)
    {
        std::puts("[R1] 对方已结束发送，本次收到 0 字节");
        return;
    }

    std::printf("[R1] 本次读到 %zd 字节\n收到原文：%s\n", n, buf);
    TemperatureRecord record{};
    if (parse_temperature_json(buf, record))
    {
        std::printf("[解析] 设备=%s，采样时间=%s，温度=%.2f\n",
                    record.device_id, record.sample_time, record.temperature);
        if (db.insert(record))
        {
            std::puts("[DB] 已向 MySQL 写入一条温度记录");
        }
    }
    else
    {
        std::fputs("[解析] 温度 JSON 格式或字段无效\n", stderr);
    }
    send_echo(fd, buf, static_cast<std::size_t>(n));
}

void accept_client(PollList &fds)
{
    sockaddr_in address{};
    socklen_t size = sizeof(address);
    int fd = accept(fds[0].fd, reinterpret_cast<sockaddr *>(&address), &size);
    if (fd < 0)
    {
        std::perror("accept");
        return;
    }
    for (std::size_t i = 1; i < fds.size(); ++i)
    {
        if (fds[i].fd < 0)
        {
            fds[i] = {fd, POLLIN, 0};
            std::printf("[S2] 客户 fd=%d，对方 %s:%u\n", fd,
                        inet_ntoa(address.sin_addr),
                        static_cast<unsigned>(ntohs(address.sin_port)));
            return;
        }
    }
    std::puts("[S2] 客户已满，关闭新连接");
    close(fd);
}

int serve(int listen_fd, TemperatureDatabase &db)
{
    PollList fds{};
    for (auto &slot : fds)
    {
        slot = {-1, POLLIN, 0};
    }
    fds[0].fd = listen_fd;
    int status = 0;
    for (;;)
    {
        if (poll(fds.data(), fds.size(), -1) < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            std::perror("poll");
            status = -10;
            break;
        }
        if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL))
        {
            std::fputs("监听套接字出现异常\n", stderr);
            status = -11;
            break;
        }
        for (std::size_t i = 1; i < fds.size(); ++i)
        {
            auto &slot = fds[i];
            if (!slot.revents)
            {
                continue;
            }
            if (slot.revents & (POLLIN | POLLHUP))
            {
                handle_client(slot.fd, db);
            }
            close(slot.fd);
            slot.fd = -1;
        }
        if (fds[0].revents & POLLIN)
        {
            accept_client(fds);
        }
    }
    for (std::size_t i = 1; i < fds.size(); ++i)
    {
        if (fds[i].fd >= 0)
        {
            close(fds[i].fd);
        }
    }
    return status;
}
}

int main(int argc, char *argv[])
{
    int port = parse_port(argc, argv);
    if (port < 0)
    {
        return port;
    }
    TemperatureDatabase db;
    if (!db.open(std::getenv("TEMP_MONITOR_MYSQL_CNF"),
                 std::getenv("TEMP_MONITOR_DB")))
    {
        return -12;
    }
    int listen_fd = open_listener(port);
    if (listen_fd < 0)
    {
        return listen_fd;
    }
    std::printf("[S1] 总机 fd=%d，端口 %d，开始监听\n", listen_fd, port);
    int status = serve(listen_fd, db);
    close(listen_fd);
    return status;
}
