#ifndef ANALYTICS_H
#define ANALYTICS_H

#include <sqlite3.h>
#include "stream_io.h"

void handle_get_history(sqlite3 *db, ClientSession *client);
void handle_get_history_detail(sqlite3 *db, ClientSession *client, const char *payload);
void handle_get_analytics(sqlite3 *db, ClientSession *client);

#endif
