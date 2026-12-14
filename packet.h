/********************************************************************************
 *      Copyright:  (C) 2026 LingYun IoT System Studio
 *                  All rights reserved.
 *
 *       Filename:  packet.h
 *    Description:  This file 
 *
 *        Version:  1.0.0(09/12/26)
 *         Author:  Guo Wenxue <guowenxue@gmail.com>
 *      ChangeLog:  1, Release initial version on "09/12/26 12:59:01"
 *                 
 ********************************************************************************/
#ifndef TEMP_MONITOR_PACKET_H
#define TEMP_MONITOR_PACKET_H

#include <stddef.h>

int packet_build_json(const char *device,const char *sample_time,
        double temperature,char *report,size_t report_size);

int packet_build_tlv(const char *device_id, const char *sample_time,
        double temperature, unsigned char *packet,
        size_t packet_size);
int packet_parse_tlv(const unsigned char *packet,
        size_t packet_len,
        char *device_id,
        size_t device_id_size,
        char *sample_time,
        size_t sample_time_size,
        double *temperature);

#endif

