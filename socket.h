/********************************************************************************
 *      Copyright:  (C) 2026 LingYun IoT System Studio
 *                  All rights reserved.
 *
 *       Filename:  socket.h
 *    Description:  This file 
 *
 *        Version:  1.0.0(07/12/26)
 *         Author:  Guo Wenxue <guowenxue@gmail.com>
 *      ChangeLog:  1, Release initial version on "07/12/26 21:28:04"
 *                 
 ********************************************************************************/
#ifndef TEMP_MONITOR_SOCKET_H
#define TEMP_MONITOR_SOCKET_H

#include <stddef.h>

int tcp_connect_server(const char *host, const char *port);
int tcp_send_all(int sockfd,const void *data,size_t len);
void tcp_close(int *sockfd);
int tcp_send_report_confirmed(const char *host, const char *port,
		                              const void *report, size_t len);



#endif

