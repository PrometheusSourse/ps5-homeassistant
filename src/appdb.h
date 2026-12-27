/* Read-only access to the console's app databases (/system_data/priv/mms/appinfo.db and app.db) and game icons.
 *
 * Uses the same safe copy-into-memory SQLite deserialization as notifications.c: never opens or locks Sony's
 * system database in place, and only re-reads when the file's modification time or size changed. */
#ifndef APPDB_H
#define APPDB_H

#include <stdbool.h>
#include <stddef.h>

#include "sources.h"

#define APPINFO_DB_PATH "/system_data/priv/mms/appinfo.db"
#define APP_DB_PATH "/system_data/priv/mms/app.db"
#define APPDB_MAX_BYTES (32L << 20)

typedef struct {
	const char* appinfo_path;
	const char* app_path;
	bool have_stamp;
	long long mtime_ns;
	long long size;
	game_entry cached[GAMES_MAX];
	int cached_count;
} appdb_reader;

void appdb_init(appdb_reader* r, const char* appinfo_path, const char* app_path);

/* Refreshes the cached title list if the database changed. Returns the number of cached titles (>= 0). */
int appdb_refresh(appdb_reader* r);

/* Looks up a title's human-readable name from the cache; returns NULL when unknown. */
const char* appdb_lookup_name(const appdb_reader* r, const char* title_id);

/* Merges base (e.g. ShadowMountPlus) and extra (app.db) game lists into out, deduplicated by title_id and sorted
 * case-insensitively by name. Returns the merged count. Pure; host-tested. */
int appdb_merge_games(const game_entry* base, int base_count, const game_entry* extra, int extra_count,
                      game_entry* out, int cap);

/* Finds icon0.png for title_id (checks /user/appmeta and /system_data/priv/appmeta). Returns true if readable. */
bool appdb_find_icon(const char* title_id, char* path_out, size_t cap);

#endif
