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
#include <cjson/cJSON.h>

#define MAX_CLIENTS 2

static int parse_temperature_json(const char *text,
        char *device_id, size_t id_size,
        char *sample_time, size_t time_size,
        double *temperature)
{
    cJSON *root = cJSON_ParseWithOpts(text, NULL, 1);
    if(!cJSON_IsObject(root))
    {
        cJSON_Delete(root);
        return -1;
    }

    const cJSON *id = cJSON_GetObjectItemCaseSensitive(root, "device_id");
    const cJSON *time_item = cJSON_GetObjectItemCaseSensitive(root, "sample_time");
    const cJSON *temp = cJSON_GetObjectItemCaseSensitive(root, "temperature");

    int rc = -1;

    if (cJSON_IsString(id) && cJSON_IsString(time_item) && cJSON_IsNumber(temp))
    {
        size_t id_len = strlen(id->valuestring);
        size_t time_len = strlen(time_item->valuestring);

        if (id_len > 0 && id_len < id_size &&
                time_len > 0 && time_len < time_size)
        {
            memcpy(device_id, id->valuestring, id_len + 1);
            memcpy(sample_time, time_item->valuestring, time_len + 1);
            *temperature = temp->valuedouble;
            rc = 0;
        }
    }

    cJSON_Delete(root);
    return rc;

}


int main(int argc ,char *argv[])
{
    int listen_fd;
    int client_fd;
    int port = 10086;
    char buf[128];
    ssize_t rv;
    struct sockaddr_in serv_addr = {0};	
    struct sockaddr_in cli_addr;
    socklen_t cli_len = sizeof(cli_addr);
    char *end;
    long parsed_port;
    int reuse = 1;
    struct pollfd fds[1+MAX_CLIENTS];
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

                if(slot == nfds)
                {
                    nfds++;
                }
            }

        }
        for(nfds_t i = 1;i < polled_nfds;i++)
        {
            if((fds[i].revents & (POLLIN | POLLHUP)) == 0)
            {
                continue;
            }
            client_fd = fds[i].fd;


        }
        for(nfds_t i = 1;i < polled_nfds;i++)
        {
            if((fds[i].revents & (POLLIN | POLLHUP)) == 0)
            {
                continue;
            }
            client_fd = fds[i].fd;
            memset(buf,0,sizeof(buf));
            rv = read(client_fd,buf,sizeof(buf) - 1);
            if (rv<0)
            {
                perror("read");
            }
            else if (rv==0)
            {
                printf("[R1]对方已结束发送，本次收到0字节\n");
            }
            else
            {	
                printf("[R1]本次读到%zd字节\n",rv);
                printf("收到原文：%s\n",buf);

                double temperature;
                if(parse_temperature_json(buf,device_id,sizeof(device_id),
                            sample_time, sizeof(sample_time),
                            &temperature) == 0)
                {
                    
                    printf("[解析]设备=%s，采样时间=%s，温度=%.2f\n",
                            device_id,sample_time,temperature);
                    const char *insert_sql =
                        "INSERT INTO temperature_records "
                        "(device_id, sample_time, temperature) VALUES (?, ?, ?);";
                    sqlite3_stmt *stmt = NULL;

                    db_rc = sqlite3_prepare_v2(db, insert_sql, -1, &stmt, NULL);
                    if (db_rc != SQLITE_OK)
                    {
                        fprintf(stderr, "准备插入语句失败：%s\n", sqlite3_errmsg(db));
                    }
                    else if (sqlite3_bind_text(stmt, 1, device_id, -1,
                                SQLITE_TRANSIENT) != SQLITE_OK ||
                            sqlite3_bind_text(stmt, 2, sample_time, -1,
                                SQLITE_TRANSIENT) != SQLITE_OK ||
                            sqlite3_bind_double(stmt, 3,
                                temperature) != SQLITE_OK)
                    {
                        fprintf(stderr, "绑定温度记录失败：%s\n", 
                                sqlite3_errmsg(db));
                    }
                    else if (sqlite3_step(stmt) != SQLITE_DONE)
                    {
                        fprintf(stderr, "写入温度记录失败：%s\n", 
                                sqlite3_errmsg(db));
                    }
                    else
                    {
                        printf("[DB] 已写入一条温度记录\n");
                    }

                    sqlite3_finalize(stmt);
                }
                else
                {
                    fprintf(stderr,"[解析] 温度 JSON 格式或字段无效\n");
                }

                for(ssize_t i=0;i<rv;i++)
                {
                    buf[i]=(char)toupper((unsigned char)buf[i]);
                }
                ssize_t written = write(client_fd,buf,rv);
                if(written<0)
                {
                    perror("write");

                }
                else
                {
                    printf("[W1] 本次写入 %zd 字节，预期 %zd 字节\n",
                            written, rv);
                }   
            }       

            close(client_fd);
            fds[i].fd = -1;
        }           
    }               

    sqlite3_close(db);
    close(listen_fd);
    printf("[S3] 已关闭客户连接和监听套接字\n");

    return 0;
}
