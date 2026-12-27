#include "appdb.h"

#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../third_party/sqlite/sqlite3.h"

void appdb_init(appdb_reader* r, const char* appinfo_path, const char* app_path)
{
	memset(r, 0, sizeof(*r));
	r->appinfo_path = appinfo_path;
	r->app_path = app_path;
}

static long long stamp_ns(const struct stat* st)
{
#if defined(__APPLE__)
	return (long long)st->st_mtimespec.tv_sec * 1000000000LL + st->st_mtimespec.tv_nsec;
#else
	return (long long)st->st_mtim.tv_sec * 1000000000LL + st->st_mtim.tv_nsec;
#endif
}

static bool valid_title_id(const char* s)
{
	size_t n = strlen(s);
	if (n < 4 || n >= 16) return false;
	for (size_t i = 0; i < n; i++) {
		char c = s[i];
		if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
	}
	return true;
}

static void column_text(sqlite3_stmt* q, int col, char* out, size_t cap)
{
	const unsigned char* t = sqlite3_column_text(q, col);
	snprintf(out, cap, "%s", t ? (const char*)t : "");
}

/* Queries a deserialized copy of appinfo.db or app.db. Returns count >= 0, or -1 if schema not matched. */
static int run_title_query(sqlite3* db, const char* sql, appdb_entry* out, int cap)
{
	sqlite3_stmt* q = NULL;
	if (sqlite3_prepare_v2(db, sql, -1, &q, NULL) != SQLITE_OK) return -1;
	sqlite3_bind_int(q, 1, cap);
	int count = 0;
	while (sqlite3_step(q) == SQLITE_ROW && count < cap) {
		char tid[16], name[96], cat[8];
		column_text(q, 0, tid, sizeof(tid));
		column_text(q, 1, name, sizeof(name));
		column_text(q, 2, cat, sizeof(cat));
		if (!valid_title_id(tid) || !name[0]) continue;
		snprintf(out[count].title_id, sizeof(out[count].title_id), "%s", tid);
		snprintf(out[count].name, sizeof(out[count].name), "%s", name);
		snprintf(out[count].category, sizeof(out[count].category), "%s", cat);
		count++;
	}
	sqlite3_finalize(q);
	return count;
}

static int read_db_file(const char* path, appdb_entry* out, int cap, long long* mtime_out, long long* size_out,
                        bool check_stamp, long long prev_mtime, long long prev_size, bool* unchanged)
{
	*unchanged = false;
	if (!path || !path[0]) return -1;
	struct stat before, after;
	if (stat(path, &before) != 0 || !S_ISREG(before.st_mode)) return -1;
	long long mtime = stamp_ns(&before);
	long long size = (long long)before.st_size;
	if (check_stamp && mtime == prev_mtime && size == prev_size) {
		*unchanged = true;
		return 0;
	}
	if (size <= 0 || size > APPDB_MAX_BYTES) return -1;
	int fd = open(path, O_RDONLY);
	if (fd < 0) return -1;
	unsigned char* buf = sqlite3_malloc64((sqlite3_uint64)size);
	long long done = 0;
	while (buf && done < size) {
		ssize_t n = read(fd, buf + done, (size_t)(size - done));
		if (n <= 0) break;
		done += n;
	}
	bool stable = buf && done == size && fstat(fd, &after) == 0 && stamp_ns(&after) == mtime &&
	              (long long)after.st_size == size;
	close(fd);
	if (!stable) {
		sqlite3_free(buf);
		*unchanged = true;
		return 0;
	}

	sqlite3* db = NULL;
	int count = -1;
	if (sqlite3_open_v2(":memory:", &db, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK) {
		sqlite3_free(buf);
		sqlite3_close(db);
		return -1;
	}
	if (sqlite3_deserialize(db, "main", buf, size, size,
	                        SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_READONLY) == SQLITE_OK) {
		/* Try PS5 appinfo.db schema first (with CATEGORY_TYPE / CATEGORY join), then app.db tbl_contentinfo variants. */
		static const char* const QUERIES[] = {
			"SELECT t.titleId, t.val, coalesce(CAST(ct.val AS TEXT), CAST(c.val AS TEXT), '') FROM tbl_appinfo t "
			"LEFT JOIN tbl_appinfo ct ON ct.titleId = t.titleId AND ct.key = 'CATEGORY_TYPE' "
			"LEFT JOIN tbl_appinfo c ON c.titleId = t.titleId AND c.key = 'CATEGORY' "
			"WHERE t.key = 'TITLE' AND t.val IS NOT NULL AND t.val != '' "
			"ORDER BY lower(t.val), t.titleId LIMIT ?1",
			"SELECT titleId, json_extract(AppInfoJson, '$.TITLE') AS name, "
			"coalesce(CAST(json_extract(AppInfoJson, '$.CATEGORY_TYPE') AS TEXT), "
			"CAST(json_extract(AppInfoJson, '$.CATEGORY') AS TEXT), '') FROM tbl_contentinfo "
			"WHERE json_valid(AppInfoJson) AND json_type(AppInfoJson, '$.TITLE') = 'text' "
			"ORDER BY lower(name), titleId LIMIT ?1",
			"SELECT titleId, titleName, coalesce(CAST(categoryType AS TEXT), '') FROM tbl_contentinfo "
			"WHERE titleName IS NOT NULL AND titleName != '' ORDER BY lower(titleName), titleId LIMIT ?1",
			"SELECT titleId, titleName, '' FROM tbl_contentinfo "
			"WHERE titleName IS NOT NULL AND titleName != '' ORDER BY lower(titleName), titleId LIMIT ?1",
		};
		for (size_t i = 0; i < sizeof(QUERIES) / sizeof(QUERIES[0]); i++) {
			count = run_title_query(db, QUERIES[i], out, cap);
			if (count > 0) break;
		}
	}
	sqlite3_close(db);
	if (count >= 0) {
		*mtime_out = mtime;
		*size_out = size;
	}
	return count;
}

int appdb_refresh(appdb_reader* r)
{
	const char* paths[2] = { r->appinfo_path, r->app_path };
	for (int i = 0; i < 2; i++) {
		if (!paths[i]) continue;
		long long mtime = 0, size = 0;
		bool unchanged = false;
		static appdb_entry next[APPDB_MAX];
		int count = read_db_file(paths[i], next, APPDB_MAX, &mtime, &size, r->have_stamp, r->mtime_ns, r->size,
		                         &unchanged);
		if (unchanged) return r->cached_count;
		if (count > 0) {
			memcpy(r->cached, next, sizeof(appdb_entry) * (size_t)count);
			r->cached_count = count;
			r->have_stamp = true;
			r->mtime_ns = mtime;
			r->size = size;
			return r->cached_count;
		}
	}
	return r->cached_count;
}

const char* appdb_lookup_name(const appdb_reader* r, const char* title_id)
{
	if (!r || !title_id || !title_id[0]) return NULL;
	for (int i = 0; i < r->cached_count; i++) {
		if (strcmp(r->cached[i].title_id, title_id) == 0) return r->cached[i].name;
	}
	return NULL;
}

static bool is_game_category(const char* cat)
{
	/* PS5 CATEGORY_TYPE: 0 = PS5 game, 61440 = PS4 game (65536 = Media app: Apple TV, Plex, Spotify, etc.).
	   Legacy CATEGORY: gd / gdc / gdd. */
	return strcmp(cat, "0") == 0 || strcmp(cat, "61440") == 0 ||
	       strcasecmp(cat, "gd") == 0 || strcasecmp(cat, "gdc") == 0 || strcasecmp(cat, "gdd") == 0;
}

bool appdb_is_game(const appdb_reader* r, const char* title_id)
{
	if (!title_id || !valid_title_id(title_id)) return false;
	/* Only PS5 (PPSA*) and PS4 (CUSA*) retail title IDs count as games; excludes NPXS* system UI and homebrew IDs. */
	if (strncmp(title_id, "PPSA", 4) != 0 && strncmp(title_id, "CUSA", 4) != 0) return false;
	/* Homebrew apps commonly use fake PPSA99xxx IDs (no retail Sony title ID is in PPSA99xxx). */
	if (strncmp(title_id, "PPSA99", 6) == 0) return false;
	if (r) {
		for (int i = 0; i < r->cached_count; i++) {
			if (strcmp(r->cached[i].title_id, title_id) == 0) {
				if (r->cached[i].category[0]) return is_game_category(r->cached[i].category);
				break;
			}
		}
	}
	return true;
}

int appdb_list_games(const appdb_reader* r, game_entry* out, int cap)
{
	if (!r || !out || cap <= 0) return 0;
	int count = 0;
	for (int i = 0; i < r->cached_count && count < cap; i++) {
		if (!appdb_is_game(r, r->cached[i].title_id)) continue;
		snprintf(out[count].title_id, sizeof(out[count].title_id), "%s", r->cached[i].title_id);
		snprintf(out[count].name, sizeof(out[count].name), "%s", r->cached[i].name);
		count++;
	}
	return count;
}

static int cmp_game(const void* a, const void* b)
{
	const game_entry* x = (const game_entry*)a;
	const game_entry* y = (const game_entry*)b;
	int c = strcasecmp(x->name, y->name);
	return c != 0 ? c : strcmp(x->title_id, y->title_id);
}

int appdb_merge_games(const game_entry* base, int base_count, const game_entry* extra, int extra_count,
                      const appdb_reader* filter_db, game_entry* out, int cap)
{
	int count = 0;
	for (int i = 0; i < base_count && count < cap; i++) {
		if (!base[i].title_id[0]) continue;
		if (filter_db && !appdb_is_game(filter_db, base[i].title_id)) continue;
		out[count++] = base[i];
	}
	for (int i = 0; i < extra_count && count < cap; i++) {
		if (!extra[i].title_id[0]) continue;
		if (filter_db && !appdb_is_game(filter_db, extra[i].title_id)) continue;
		bool seen = false;
		for (int j = 0; j < count; j++) {
			if (strcmp(out[j].title_id, extra[i].title_id) == 0) {
				/* Prefer a real name over a fallback title_id. */
				if (strcmp(out[j].name, out[j].title_id) == 0 && extra[i].name[0])
					snprintf(out[j].name, sizeof(out[j].name), "%s", extra[i].name);
				seen = true;
				break;
			}
		}
		if (!seen) out[count++] = extra[i];
	}
	if (count > 1) qsort(out, (size_t)count, sizeof(game_entry), cmp_game);
	return count;
}

bool appdb_find_icon(const char* title_id, char* path_out, size_t cap)
{
	if (!valid_title_id(title_id)) return false;
	static const char* const ROOTS[] = {
		"/user/appmeta",
		"/user/appmeta/external",
		"/system_data/priv/appmeta",
		"/system_data/priv/appmeta/external",
	};
	for (size_t i = 0; i < sizeof(ROOTS) / sizeof(ROOTS[0]); i++) {
		char path[256];
		int n = snprintf(path, sizeof(path), "%s/%s/icon0.png", ROOTS[i], title_id);
		if (n > 0 && (size_t)n < sizeof(path) && access(path, R_OK) == 0) {
			snprintf(path_out, cap, "%s", path);
			return true;
		}
	}
	return false;
}
