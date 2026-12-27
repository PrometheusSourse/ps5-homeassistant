/* Watches the console's screenshot and video capture directories (/user/av_contents/photo and /video)
 * for newly created files and turns them into Home Assistant live events ("media": "screenshot" / "video"). */
#ifndef MEDIA_H
#define MEDIA_H

#include <stdbool.h>

#include "events.h"

#define MEDIA_PHOTO_DIR "/user/av_contents/photo"
#define MEDIA_VIDEO_DIR "/user/av_contents/video"

typedef struct {
	const char* photo_dir;
	const char* video_dir;
	bool seen;
	long long last_photo_ns;
	long long last_video_ns;
} media_watcher;

void media_init(media_watcher* w, const char* photo_dir, const char* video_dir);

/* Scans photo_dir and video_dir (bounded depth/entries). The first call sets the baseline and returns 0.
 * Subsequent calls emit up to 2 events (newest screenshot / newest video clip). */
int media_poll(media_watcher* w, console_event* out, int cap);

#endif
