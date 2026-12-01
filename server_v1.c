#include <stdio.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <ctype.h>
#include <string.h>
#include <stdlib.h>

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
	printf("[S1]总机 fd = %d,端口 %d,开始监听\n",listen_fd,port);
	client_fd = accept(listen_fd,(struct sockaddr *)&cli_addr,&cli_len);

	if(client_fd == -1)
	{
		perror("accept");
		close(listen_fd);
		return -4;
	}
	printf("[S2]领进门，发门牌 fd=%d,对方%s:%d\n",client_fd,inet_ntoa(cli_addr.sin_addr),ntohs(cli_addr.sin_port));
	rv = read(client_fd,buf,sizeof(buf));
	if (rv<0)
	{
		perror("read");
		return -5;
	}
	else if (rv==0)
	{
		printf("[R1]对方已结束发送，本次收到0字节\n");
	}
	else
	{
		printf("[R1]本次读到%zd字节\n",rv);
		for(ssize_t i=0;i<rv;i++)
		{
			buf[i]=(char)toupper((unsigned char)buf[i]);
		}
		ssize_t written = write(client_fd,buf,rv);
		if(written<0)
		{
			perror("write");
			return -6;
		}
		else
		{
			printf("[W1] 本次写入 %zd 字节，预期 %zd 字节\n", written, rv);
		}
	}
	close(client_fd);
	close(listen_fd);
	printf("[S3]已关闭客户连接和监听套接字\n");

	return 0;



}
