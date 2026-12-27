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
#define APPDB_MAX 192

typedef struct {
	char title_id[16];
	char name[96];
	char category[8]; /* PS5 appinfo CATEGORY (e.g. "gd", "gdc", "gdd" for games; "gde"/"ac"/etc. for apps) */
} appdb_entry;

typedef struct {
	const char* appinfo_path;
	const char* app_path;
	bool have_stamp;
	long long mtime_ns;
	long long size;
	appdb_entry cached[APPDB_MAX];
	int cached_count;
} appdb_reader;

void appdb_init(appdb_reader* r, const char* appinfo_path, const char* app_path);

/* Refreshes the cached title list if the database changed. Returns the number of cached titles (>= 0). */
int appdb_refresh(appdb_reader* r);

/* Looks up a title's human-readable name from the cache (all titles, apps included); returns NULL when unknown. */
const char* appdb_lookup_name(const appdb_reader* r, const char* title_id);

/* True when title_id looks like a real PS5/PS4 game (PPSA/CUSA, not NPXS/homebrew PPSA99xxx, and if the DB knows
   its CATEGORY, it is a game category: gd / gdc / gdd). Used to keep system & media apps out of the game select. */
bool appdb_is_game(const appdb_reader* r, const char* title_id);

/* Extracts only real games from the cached DB into out. Returns count. */
int appdb_list_games(const appdb_reader* r, game_entry* out, int cap);

/* Merges base (e.g. ShadowMountPlus) and extra (app.db) game lists into out, deduplicated by title_id and sorted
 * case-insensitively by name. When filter_db is non-NULL, non-game entries are excluded via appdb_is_game(). */
int appdb_merge_games(const game_entry* base, int base_count, const game_entry* extra, int extra_count,
                      const appdb_reader* filter_db, game_entry* out, int cap);

/* Finds icon0.png for title_id (checks /user/appmeta and /system_data/priv/appmeta). Returns true if readable. */
bool appdb_find_icon(const char* title_id, char* path_out, size_t cap);

#endif
