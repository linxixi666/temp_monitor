#include <stdio.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <poll.h>
#include <errno.h>
#include <sqlite3.h>
#include "packet.h"

#define MAX_CLIENTS 2
#define TLV_HEADER_SIZE 2
#define TLV_MAX_PACKET_SIZE (TLV_HEADER_SIZE + 255)

struct client_buffer
{
    unsigned char data[TLV_MAX_PACKET_SIZE];
    size_t used;
};

static int receive_tlv_packet(int fd, struct client_buffer *client)
{
    ssize_t rv;
    size_t packet_len;

    if (client->used >= sizeof(client->data))
    {
        return -1;
    }

    do
    {
        rv = read(fd,
                client->data + client->used,
                sizeof(client->data) - client->used);
    } while (rv < 0 && errno == EINTR);

    if (rv < 0)
    {
        if (errno == EAGAIN || errno == EWOULDBLOCK)
        {
            return 0;
        }

        perror("read");
        return -1;
    }

    if (rv == 0)
    {
        return -1;
    }

    client->used += (size_t)rv;

    if (client->used < TLV_HEADER_SIZE)
    {
        return 0;
    }

    if (client->data[0] != 0x10)
    {
        return -1;
    }

    packet_len = TLV_HEADER_SIZE + client->data[1];

    if (client->used > packet_len)
    {
        return -1;
    }

    if (client->used < packet_len)
    {
        return 0;
    }

    return 1;
}


static int save_temperature_record(sqlite3 *db, const char *device_id,
        const char *sample_time, double temperature)
{
    const char *sql =
        "INSERT INTO temperature_records "
        "(device_id, sample_time, temperature) VALUES (?, ?, ?)";
    sqlite3_stmt *stmt = NULL;
    int result = -1;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK)
    {
        fprintf(stderr, "准备插入语句失败：%s\n", sqlite3_errmsg(db));
        return -1;
    }

    if (sqlite3_bind_text(stmt, 1, device_id, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
            sqlite3_bind_text(stmt, 2, sample_time, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
            sqlite3_bind_double(stmt, 3, temperature) != SQLITE_OK)
    {
        fprintf(stderr, "绑定温度记录失败：%s\n", sqlite3_errmsg(db));
    }
    else if (sqlite3_step(stmt) != SQLITE_DONE)
    {
        fprintf(stderr, "写入温度记录失败：%s\n", sqlite3_errmsg(db));
    }
    else
    {
        result = 0;
    }

    sqlite3_finalize(stmt);
    return result;
}

int main(int argc ,char *argv[])
{
    int listen_fd;
    int client_fd;
    int port = 10086;
    struct sockaddr_in serv_addr = {0};	
    struct sockaddr_in cli_addr;
    socklen_t cli_len = sizeof(cli_addr);
    char *end;
    long parsed_port;
    int reuse = 1;
    struct pollfd fds[1+MAX_CLIENTS];
    struct client_buffer clients[1 + MAX_CLIENTS] = {0};
    nfds_t nfds = 1; 
    int ready;
    char device_id[32];
    char sample_time[20];
    sqlite3 *db = NULL;
    int db_rc;		

    if(argc !=1)
    {
        if(argc!=3||strcmp(argv[1],"-p")!=0)
        {
            fprintf(stderr,"用法：%s [-p 端口]\n",argv[0]);
            return -7;
        }
        parsed_port = strtol(argv[2],&end,10);
        if(end == argv[2] || *end!='\0' || parsed_port<1 || parsed_port>65535)
        {
            fprintf(stderr,"端口无效：%s,请输入1-65535之间整数\n",argv[2]);
            return -8;
        }
        port = (int)parsed_port;
    }

    listen_fd=socket(AF_INET,SOCK_STREAM,0);
    if(listen_fd == -1)
    {
        perror("socket");
        return -1;
    }

    if(setsockopt(listen_fd,SOL_SOCKET,SO_REUSEADDR,&reuse,sizeof(reuse)) == -1)
    {
        perror("setsockopt");
        close(listen_fd);
        return -9;
    }

    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if(bind(listen_fd,(struct sockaddr *)&serv_addr,sizeof(serv_addr)) == -1)
    {
        perror("bind");
        close(listen_fd);
        return -2;
    }

    if(listen(listen_fd,13) == -1)
    {
        perror("listen");
        close(listen_fd);
        return -3;
    }

    db_rc = sqlite3_open("temperature.db",&db);
    if(db_rc != SQLITE_OK)
    {
        fprintf(stderr,"打开temperature.db失败：%s\n",sqlite3_errstr(db_rc));
        sqlite3_close(db);
        close(listen_fd);
        return -12;
    }
    printf("[DB]已打开temperature\n");	
    const char *create_table_sql =
        "CREATE TABLE IF NOT EXISTS temperature_records ("
        "device_id TEXT NOT NULL,"
        "sample_time TEXT NOT NULL,"
        "temperature REAL NOT NULL"
        ");";
    db_rc = sqlite3_exec(db,create_table_sql,NULL,NULL,NULL);
    if(db_rc != SQLITE_OK)
    {
        fprintf(stderr,"创建温度记录表失败：%s\n",sqlite3_errmsg(db));
        sqlite3_close(db);
        close(listen_fd);
        return -13; 
    }	
    printf("[DB]温度记录表已就绪\n");

    printf("[S1]总机 fd = %d,端口 %d,开始监听\n",listen_fd,port);

    fds[0].fd = listen_fd;
    fds[0].events = POLLIN; 

    while(1)
    {
        nfds_t polled_nfds = nfds;	

        do
        {
            ready = poll(fds,polled_nfds,-1);
        }while(ready < 0 && errno == EINTR);

        if(ready<0)
        {
            perror("poll");
            sqlite3_close(db);    
            close(listen_fd);    
            return -10;
        }

        if(fds[0].revents & (POLLERR | POLLHUP | POLLNVAL))
        {
            fprintf(stderr, "监听套接字出现异常，revents=%d\n", fds[0].revents);
            sqlite3_close(db);    
            close(listen_fd);
            return -11;
        }
        if(fds[0].revents & POLLIN)
        {
            client_fd = accept(listen_fd,(struct sockaddr *)&cli_addr,&cli_len);

            if(client_fd == -1)
            {
                perror("accept");
                sqlite3_close(db);    
                close(listen_fd);
                return -4;
            }
            printf("[S2]领进门，发门牌 fd=%d,对方%s:%d\n",client_fd,inet_ntoa(cli_addr.sin_addr)
                    ,ntohs(cli_addr.sin_port));

            nfds_t slot = 1;
            while(slot < nfds && fds[slot].fd >=0)
            {
                slot++;
            }

            if(slot == 1 + MAX_CLIENTS)
            {
                printf("S2客户已满，关闭新连接\n");
                close(client_fd);
            }
            else
            {
                fds[slot].fd = client_fd;
                fds[slot].events = POLLIN;
                fds[slot].revents = 0;
                clients[slot].used = 0;

                if(slot == nfds)
                {
                    nfds++;
                }
            }

        }

        for (nfds_t i = 1; i < polled_nfds; i++)
        {
            if (fds[i].fd < 0 || fds[i].revents == 0)
            {
                continue;
            }

            client_fd = fds[i].fd;

            struct client_buffer *client = &clients[i];
            int rc = -1;

            if (fds[i].revents & (POLLIN | POLLHUP))
            {
                rc = receive_tlv_packet(client_fd, client);
            }

            if (rc == 0)
            {
                continue;
            }

            if (rc == 1)
            {
                double temperature;

                printf("[R1] 收到完整 TLV 报文，共 %zu 字节\n",
                        client->used);

                if (packet_parse_tlv(client->data, client->used,
                            device_id, sizeof(device_id),
                            sample_time, sizeof(sample_time),
                            &temperature) == 0)
                {
                    printf("[解析] 设备=%s，采样时间=%s，温度=%.2f\n",
                            device_id, sample_time, temperature);

                    if (save_temperature_record(db, device_id,
                                sample_time, temperature) == 0)
                    {
                        ssize_t n;

                        printf("[DB] 已写入一条温度记录\n");

                        do
                        {
                            n = send(client_fd, "1", 1, MSG_NOSIGNAL);
                        } while (n < 0 && errno == EINTR);

                        if (n < 0)
                        {
                            perror("send 入库确认");
                        }
                    }
                }
                else
                {
                    fprintf(stderr, "[解析] TLV 报文格式无效\n");
                }
            }

            close(client_fd);
            fds[i].fd = -1;
            client->used = 0;
        }

}               

sqlite3_close(db);
close(listen_fd);
printf("[S3] 已关闭客户连接和监听套接字\n");

return 0;
}
