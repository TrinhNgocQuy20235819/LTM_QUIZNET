#ifndef LOGGER_H
#define LOGGER_H

#include <sqlite3.h>
#include "stream_io.h"

/**
 * Ghi nhật ký sự kiện mạng song song vào:
 *  1. File văn bản: network.log (an toàn đa luồng với pthread_mutex)
 *  2. Bảng SQLite: activity_logs
 */
void log_network_event(sqlite3 *db, const ClientSession *client,
                       const char *event, const char *status, const char *details);

#endif