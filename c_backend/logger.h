/* [TV2] logger.h - Ghi nhật ký hoạt động mạng ra file và SQLite */
#ifndef LOGGER_H
#define LOGGER_H

#include "stream_io.h"

void log_network_event(const ClientSession *client, const char *cmd, const char *detail);

#endif
