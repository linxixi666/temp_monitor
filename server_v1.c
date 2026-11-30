#include <stdio.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>

int main()
{
	int listen_fd;
	int client_fd;
	int port = 10086;
	struct sockaddr_in serv_addr = {0};	
	struct sockaddr_in cli_addr;
	socklen_t cli_len = sizeof(cli_addr);

	listen_fd=socket(AF_INET,SOCK_STREAM,0);
	if(listen_fd == -1)
	{
		perror("socket");
		return -1;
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

	close(client_fd);
	close(listen_fd);
	printf("[S3]已关闭客户连接和监听套接字\n");

	return 0;



}
