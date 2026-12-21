/*********************************************************************************
 *      Copyright:  (C) 2026 LingYun IoT System Studio
 *                  All rights reserved.
 *
 *       Filename:  socket.c
 *    Description:  This file 
 *                 
 *        Version:  1.0.0(07/12/26)
 *         Author:  Guo Wenxue <guowenxue@gmail.com>
 *      ChangeLog:  1, Release initial version on "07/12/26 21:30:40"
 *                 
 ********************************************************************************/
#include "socket.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>
#include <sys/time.h>

int tcp_connect_server(const char *host, const char *port)
{
	struct addrinfo hints;
	struct addrinfo *res = NULL;
	struct addrinfo *rp;
	const struct sockaddr_in *addr;
	int sockfd = -1;
	int rc;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;

	rc = getaddrinfo(host, port, &hints, &res);
	if (rc != 0)
	{
		fprintf(stderr, "解析 %s 失败：%s\n", host, gai_strerror(rc));
		return -11;
	}

	for (rp = res; rp != NULL; rp = rp->ai_next)
	{
		addr = (const struct sockaddr_in *)rp->ai_addr;
		printf("[C3] 尝试连接 %s:%u\n",
				inet_ntoa(addr->sin_addr),
				(unsigned int)ntohs(addr->sin_port));

		sockfd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
		if (sockfd < 0)
		{
			perror("socket");
			continue;
		}

		if (connect(sockfd, rp->ai_addr, rp->ai_addrlen) == 0)
		{
			break;
		}

		perror("connect");
		tcp_close(&sockfd);
	}

	freeaddrinfo(res);

	if (sockfd < 0)
	{
		fprintf(stderr, "未能连接到 %s:%s\n", host, port);
		return -12;
	}

	return sockfd;
}

int tcp_send_all(int sockfd, const void *data, size_t len)
{
	size_t sent = 0;
	const unsigned char *bytes = data;

	while (sent < len)
	{
		ssize_t n = send(sockfd, bytes + sent, len - sent, MSG_NOSIGNAL);

		if (n < 0 && errno == EINTR)
		{
			continue;
		}

		if (n < 0)
		{
			perror("send");
			return -1;
		}

		if (n == 0)
		{
			fprintf(stderr, "发送温度记录时，本次发送了 0 字节\n");
			return -1;
		}

		sent += (size_t)n;
	}

	return 0;
}

void tcp_close(int *sockfd)
{
	if (*sockfd >= 0)
	{
		if (close(*sockfd) < 0)
		{
			perror("close socket");
		}

		*sockfd = -1;
	}
}

int tcp_send_report_confirmed(const char *host, const char *port,
		const void *report, size_t len)
{
	struct timeval timeout = { .tv_sec = 3, .tv_usec = 0 };
	char ack;
	ssize_t n;
	int result = -1;
	int sockfd = tcp_connect_server(host, port);

	if (sockfd < 0)
	{
		return -1;
	}

	if (setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO,
				&timeout, sizeof(timeout)) < 0)
	{
		perror("setsockopt SO_RCVTIMEO");
	}
	else if (tcp_send_all(sockfd, report, len) >= 0)
	{
		do
		{
			n = recv(sockfd, &ack, sizeof(ack), 0);
		} while (n < 0 && errno == EINTR);

		if (n == 1 && ack == '1')
		{
			result = 0;
		}
		else if (n < 0)
		{
			perror("recv 入库确认");
		}
		else
		{
			fprintf(stderr, "服务端未返回预期的入库确认\n");
		}
	}

	tcp_close(&sockfd);
	return result;
}
