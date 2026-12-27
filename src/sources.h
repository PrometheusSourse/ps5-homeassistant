/* What the bridge publishes, read from ps5-exporter's /metrics (127.0.0.1:9100) and ps5-signal (127.0.0.1:9150). */
#ifndef SOURCES_H
#define SOURCES_H

#include <stdbool.h>
#include <stddef.h>

#define EXPORTER_PORT 9100
#define SIGNAL_PORT 9150

/* A value with have = false is published as null (HA shows it as unknown), never as 0. */
typedef struct {
	bool have;
	double value;
} reading;

typedef struct {
	bool exporter;          /* ps5-exporter answered */
	bool signal;            /* ps5-signal answered */
	reading temperature;    /* hottest sensor, C */
	reading cpu_temperature;/* CPU sensor, C */
	reading soc_temperature;/* hottest SoC sensor, C */
	reading power;          /* ps5_power_watts */
	reading gpu_power;      /* rail 0 */
	reading fan;            /* percent */
	reading cpu_load;       /* percent, average over the logical CPUs */
	reading gpu_clock;      /* MHz */
	reading fps;
	reading fps_min;        /* lowest 250ms FPS window over 4s */
	reading frametime;      /* ms */
	reading uptime;         /* seconds */
	reading operating_hours;/* lifetime hours powered on */
	reading power_cycles;   /* lifetime boot/shutdown cycles */
	reading direct_memory_free; /* bytes, largest free direct memory block */
	reading wired_memory;   /* bytes, system VM0 wired memory */
	reading free_space;     /* bytes free on /user */
	reading free_m2;        /* bytes free on M.2 / /mnt/ext0 */
	reading free_ext;       /* bytes free on the extended storage, /mnt/ext1 */
	reading free_usb;       /* bytes free on the first USB drive, /mnt/usb0 */
	reading free_usb1;      /* bytes free on the second USB drive, /mnt/usb1 */
	reading wifi_rssi;      /* percent 0..100 when on Wi-Fi */
	reading storage_progress; /* percent 0..100 while ShadowMountPlus job is active */
	reading game_session;   /* seconds the current game has been running */
	bool have_usb_power;
	bool usb_power;
	bool have_disc_power;
	bool disc_power;
	bool storage_active;
	bool thermal_alert;     /* autonomous watchdog alert active */
	bool game_running;
	char game_id[16];       /* title ID, "" when none */
	char game_name[128];    /* from ShadowMountPlus or app.db, "" when unknown */
	char active_user[64];   /* foreground user profile name */
	char net_device[16];    /* wired / wifi */
	char wifi_ssid[64];
	char failed_collectors[160]; /* failed core exporter collectors, "" when all ok */
	char events_status[128];     /* notification/event diagnostics, "" when all ok */
	/* ps5-signal live state (from GET /status) */
	bool signal_temp_led;
	int signal_beeper_volume;    /* -1 unknown, 0 high, 1 medium, 2 low */
	bool signal_led_held;
	int signal_blue, signal_white, signal_amber;
	char model[64];
	char firmware[16];
	char exporter_version[16];
	char address[16];       /* the console's IPv4 address on the network, "" when unknown */
} readings;

/* ShadowMountPlus' current or last storage job (copy, move, unpack, delete), from its HTTP API on 127.0.0.1:10101. */
#define SHADOWMOUNT_PORT 10101

typedef struct {
	bool have;              /* ShadowMountPlus answered with a job */
	bool active;            /* true while job is currently running */
	bool have_progress;
	double progress_percent;
	long long job_id;
	char state[16];         /* preparing ... completed, failed, cancelled */
	char operation[16];     /* copy, move, unpack, delete */
	char title_id[16];
	char destination[256];
	char error[128];        /* result_error, "" when none */
} storage_status;

/* A title ShadowMountPlus or app.db lists (games and homebrew; decision log D14). */
#define GAMES_MAX 128

typedef struct {
	char title_id[16];
	char name[96];
} game_entry;

/* Reads the subset of Prometheus text the bridge needs into out (pure; tested on the host). */
void sources_parse_metrics(const char* text, size_t length, readings* out);
/* Reads ps5-signal's GET /status JSON into out (pure; tested on the host). */
void sources_parse_signal_status(const char* text, size_t length, readings* out);
/* Reads ShadowMountPlus' storage status answer into out (pure; tested on the host). */
void sources_parse_storage(const char* text, storage_status* out);
/* Asks both services. */
void sources_read(readings* out);
/* Asks ShadowMountPlus for its storage job; out->have is false when it does not answer or has had no job. */
void sources_read_storage(storage_status* out);
/* Reads ShadowMountPlus' game list answer, sorted by name (pure; tested on the host). The count, or -1 when it is
   not a game list. */
int sources_parse_games(const char* text, game_entry* out, int cap);
/* Asks ShadowMountPlus for its titles; -1 when it does not answer. */
int sources_read_games(game_entry* out, int cap);

#endif
