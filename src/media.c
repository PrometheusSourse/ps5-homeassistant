#include "media.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "buf.h"

#define MEDIA_MAX_DEPTH 3
#define MEDIA_MAX_FILES 2048

void media_init(media_watcher* w, const char* photo_dir, const char* video_dir)
{
	memset(w, 0, sizeof(*w));
	w->photo_dir = photo_dir;
	w->video_dir = video_dir;
}

static long long stamp_ns(const struct stat* st)
{
#if defined(__APPLE__)
	return (long long)st->st_mtimespec.tv_sec * 1000000000LL + st->st_mtimespec.tv_nsec;
#else
	return (long long)st->st_mtim.tv_sec * 1000000000LL + st->st_mtim.tv_nsec;
#endif
}

static bool has_ext(const char* name, const char* const* exts, size_t count)
{
	const char* dot = strrchr(name, '.');
	if (!dot) return false;
	for (size_t i = 0; i < count; i++) {
		if (strcasecmp(dot, exts[i]) == 0) return true;
	}
	return false;
}

typedef struct {
	const char* const* exts;
	size_t ext_count;
	long long newest_ns;
	char newest_name[128];
	int visited;
} scan_ctx;

static void scan_dir(const char* path, int depth, scan_ctx* ctx)
{
	if (depth > MEDIA_MAX_DEPTH || ctx->visited >= MEDIA_MAX_FILES) return;
	DIR* d = opendir(path);
	if (!d) return;
	struct dirent* e;
	while ((e = readdir(d)) != NULL && ctx->visited < MEDIA_MAX_FILES) {
		if (e->d_name[0] == '.') continue;
		ctx->visited++;
		char child[512];
		int n = snprintf(child, sizeof(child), "%s/%s", path, e->d_name);
		if (n <= 0 || (size_t)n >= sizeof(child)) continue;
		struct stat st;
		if (stat(child, &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			scan_dir(child, depth + 1, ctx);
		} else if (S_ISREG(st.st_mode) && has_ext(e->d_name, ctx->exts, ctx->ext_count)) {
			long long ns = stamp_ns(&st);
			if (ns > ctx->newest_ns) {
				ctx->newest_ns = ns;
				snprintf(ctx->newest_name, sizeof(ctx->newest_name), "%.*s", (int)(sizeof(ctx->newest_name) - 1),
				         e->d_name);
			}
		}
	}
	closedir(d);
}

static void add_json_escaped(Buf* b, const char* text)
{
	for (size_t i = 0; text[i]; i++) {
		unsigned char c = (unsigned char)text[i];
		if (c < 32) continue;
		if (c == '"' || c == '\\') buf_addf(b, "\\%c", c);
		else buf_addf(b, "%c", c);
	}
}

static int emit_media(const char* kind, const char* filename, console_event* e)
{
	snprintf(e->object, sizeof(e->object), "media");
	Buf b;
	buf_init(&b, e->payload, sizeof(e->payload));
	buf_addf(&b, "{\"event_type\":\"%s\",\"file\":\"", kind);
	add_json_escaped(&b, filename);
	buf_addf(&b, "\"}");
	return b.truncated ? 0 : 1;
}

int media_poll(media_watcher* w, console_event* out, int cap)
{
	static const char* const PHOTO_EXTS[] = { ".jpg", ".jpeg", ".png", ".jxr", ".webp" };
	static const char* const VIDEO_EXTS[] = { ".mp4", ".webm" };
	scan_ctx photo = { PHOTO_EXTS, sizeof(PHOTO_EXTS) / sizeof(PHOTO_EXTS[0]), 0, { 0 }, 0 };
	scan_ctx video = { VIDEO_EXTS, sizeof(VIDEO_EXTS) / sizeof(VIDEO_EXTS[0]), 0, { 0 }, 0 };

	if (w->photo_dir) scan_dir(w->photo_dir, 0, &photo);
	if (w->video_dir) scan_dir(w->video_dir, 0, &video);

	if (!w->seen) {
		w->seen = true;
		w->last_photo_ns = photo.newest_ns;
		w->last_video_ns = video.newest_ns;
		return 0;
	}
	int n = 0;
	if (photo.newest_ns > w->last_photo_ns && photo.newest_name[0]) {
		w->last_photo_ns = photo.newest_ns;
		if (n < cap) n += emit_media("screenshot", photo.newest_name, &out[n]);
	}
	if (video.newest_ns > w->last_video_ns && video.newest_name[0]) {
		w->last_video_ns = video.newest_ns;
		if (n < cap) n += emit_media("video", video.newest_name, &out[n]);
	}
	return n;
}
