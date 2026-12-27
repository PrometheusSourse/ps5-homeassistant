#include "discovery.h"

#include <stdio.h>

#include "json.h"
#include <string.h>

/* One entity: its component and object id, and the JSON members that differ per entity. */
typedef struct {
	const char* component;
	const char* object;
	const char* name;
	const char* members; /* without the leading comma */
	bool needs_signal;   /* also unavailable while ps5-signal does not answer */
	bool power;          /* only while power actions are on; otherwise its discovery is removed */
	bool keeps_value;    /* no availability: keeps its last value while the console sleeps */
} entity;

#define VALUE(key) "\"value_template\":\"{{ value_json." key " }}\""

static const entity ENTITIES[] = {
	{ "sensor", "temperature", "Temperature",
	  "\"device_class\":\"temperature\",\"unit_of_measurement\":\"\xC2\xB0" "C\",\"state_class\":\"measurement\"," VALUE("temperature"), false, false, false },
	{ "sensor", "cpu_temperature", "CPU temperature",
	  "\"device_class\":\"temperature\",\"unit_of_measurement\":\"\xC2\xB0" "C\",\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\"," VALUE("cpu_temperature"), false, false, false },
	{ "sensor", "soc_temperature", "SoC temperature",
	  "\"device_class\":\"temperature\",\"unit_of_measurement\":\"\xC2\xB0" "C\",\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\"," VALUE("soc_temperature"), false, false, false },
	{ "sensor", "power", "Power",
	  "\"device_class\":\"power\",\"unit_of_measurement\":\"W\",\"state_class\":\"measurement\"," VALUE("power"), false, false, false },
	{ "sensor", "gpu_power", "GPU power",
	  "\"device_class\":\"power\",\"unit_of_measurement\":\"W\",\"state_class\":\"measurement\"," VALUE("gpu_power"), false, false, false },
	{ "sensor", "fan", "Fan",
	  "\"unit_of_measurement\":\"%\",\"state_class\":\"measurement\",\"icon\":\"mdi:fan\"," VALUE("fan"), false, false, false },
	{ "sensor", "cpu_load", "CPU load",
	  "\"unit_of_measurement\":\"%\",\"state_class\":\"measurement\",\"icon\":\"mdi:cpu-64-bit\"," VALUE("cpu_load"), false, false, false },
	{ "sensor", "gpu_clock", "GPU clock",
	  "\"device_class\":\"frequency\",\"unit_of_measurement\":\"MHz\",\"state_class\":\"measurement\"," VALUE("gpu_clock"), false, false, false },
	{ "sensor", "fps", "Frame rate",
	  "\"unit_of_measurement\":\"fps\",\"state_class\":\"measurement\",\"icon\":\"mdi:speedometer\"," VALUE("fps"), false, false, false },
	{ "sensor", "fps_min", "Frame rate (min)",
	  "\"unit_of_measurement\":\"fps\",\"state_class\":\"measurement\",\"icon\":\"mdi:speedometer-slow\",\"entity_category\":\"diagnostic\"," VALUE("fps_min"), false, false, false },
	{ "sensor", "frametime", "Frame time",
	  "\"device_class\":\"duration\",\"unit_of_measurement\":\"ms\",\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\"," VALUE("frametime"), false, false, false },
	{ "sensor", "game", "Game", "\"icon\":\"mdi:gamepad-variant\"," VALUE("game"), false, false, false },
	{ "sensor", "game_id", "Game title ID", "\"icon\":\"mdi:identifier\",\"entity_category\":\"diagnostic\"," VALUE("game_id"), false, false, false },
	{ "sensor", "game_session", "Game session",
	  "\"device_class\":\"duration\",\"unit_of_measurement\":\"s\",\"icon\":\"mdi:timer-play\"," VALUE("game_session"), false, false, false },
	{ "sensor", "active_user", "Active user", "\"icon\":\"mdi:account\"," VALUE("active_user"), false, false, false },
	{ "sensor", "uptime", "Uptime",
	  "\"device_class\":\"duration\",\"unit_of_measurement\":\"s\",\"entity_category\":\"diagnostic\"," VALUE("uptime"), false, false, false },
	{ "sensor", "operating_hours", "Operating time",
	  "\"device_class\":\"duration\",\"unit_of_measurement\":\"h\",\"state_class\":\"total_increasing\",\"suggested_display_precision\":1,\"entity_category\":\"diagnostic\"," VALUE("operating_hours"), false, false, false },
	{ "sensor", "power_cycles", "Power cycles",
	  "\"state_class\":\"total_increasing\",\"icon\":\"mdi:counter\",\"entity_category\":\"diagnostic\"," VALUE("power_cycles"), false, false, false },
	{ "sensor", "direct_memory_free", "Direct memory free",
	  "\"device_class\":\"data_size\",\"unit_of_measurement\":\"GB\",\"suggested_display_precision\":2,\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\"," VALUE("direct_memory_free"), false, false, false },
	{ "sensor", "wired_memory", "Wired memory",
	  "\"device_class\":\"data_size\",\"unit_of_measurement\":\"GB\",\"suggested_display_precision\":2,\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\"," VALUE("wired_memory"), false, false, false },
	{ "sensor", "free_space", "Free space",
	  "\"device_class\":\"data_size\",\"unit_of_measurement\":\"GB\",\"suggested_display_precision\":1,\"state_class\":\"measurement\"," VALUE("free_space"), false, false, false },
	{ "sensor", "free_m2", "Free space (M.2 SSD)",
	  "\"device_class\":\"data_size\",\"unit_of_measurement\":\"GB\",\"suggested_display_precision\":1,\"state_class\":\"measurement\"," VALUE("free_m2"), false, false, false },
	{ "sensor", "free_ext", "Free space (extended storage)",
	  "\"device_class\":\"data_size\",\"unit_of_measurement\":\"GB\",\"suggested_display_precision\":1,\"state_class\":\"measurement\"," VALUE("free_ext"), false, false, false },
	{ "sensor", "free_usb", "Free space (USB)",
	  "\"device_class\":\"data_size\",\"unit_of_measurement\":\"GB\",\"suggested_display_precision\":1,\"state_class\":\"measurement\"," VALUE("free_usb"), false, false, false },
	{ "sensor", "free_usb1", "Free space (USB 2)",
	  "\"device_class\":\"data_size\",\"unit_of_measurement\":\"GB\",\"suggested_display_precision\":1,\"state_class\":\"measurement\"," VALUE("free_usb1"), false, false, false },
	{ "sensor", "storage_progress", "Storage job progress",
	  "\"unit_of_measurement\":\"%\",\"suggested_display_precision\":1,\"icon\":\"mdi:progress-download\"," VALUE("storage_progress"), false, false, false },
	{ "sensor", "ip_address", "IP address",
	  "\"icon\":\"mdi:ip-network\",\"entity_category\":\"diagnostic\"," VALUE("ip_address"), false, false, true },
	{ "sensor", "net_device", "Network connection",
	  "\"icon\":\"mdi:ethernet\",\"entity_category\":\"diagnostic\"," VALUE("net_device"), false, false, false },
	{ "sensor", "wifi_rssi", "Wi-Fi signal",
	  "\"unit_of_measurement\":\"%\",\"state_class\":\"measurement\",\"icon\":\"mdi:wifi\",\"entity_category\":\"diagnostic\"," VALUE("wifi_rssi"), false, false, false },
	{ "sensor", "exporter_status", "Exporter collectors",
	  "\"icon\":\"mdi:heart-pulse\",\"entity_category\":\"diagnostic\"," VALUE("exporter_status"), false, false, false },
	{ "sensor", "events_status", "Events status",
	  "\"icon\":\"mdi:bell-check\",\"entity_category\":\"diagnostic\"," VALUE("events_status"), false, false, false },
	{ "binary_sensor", "game_running", "Game running",
	  "\"icon\":\"mdi:controller\",\"payload_on\":true,\"payload_off\":false," VALUE("game_running"), false, false, false },
	{ "binary_sensor", "storage_active", "Storage job active",
	  "\"device_class\":\"running\",\"icon\":\"mdi:harddisk\",\"payload_on\":true,\"payload_off\":false," VALUE("storage_active"), false, false, false },
	{ "binary_sensor", "usb_power", "USB power",
	  "\"device_class\":\"power\",\"entity_category\":\"diagnostic\",\"payload_on\":true,\"payload_off\":false," VALUE("usb_power"), false, false, false },
	{ "binary_sensor", "disc_drive_power", "Disc drive power",
	  "\"device_class\":\"power\",\"entity_category\":\"diagnostic\",\"payload_on\":true,\"payload_off\":false," VALUE("disc_drive_power"), false, false, false },
	{ "binary_sensor", "thermal_alert", "Thermal alert",
	  "\"device_class\":\"heat\",\"payload_on\":true,\"payload_off\":false," VALUE("thermal_alert"), false, false, false },
	{ "binary_sensor", "exporter", "ps5-exporter",
	  "\"device_class\":\"connectivity\",\"entity_category\":\"diagnostic\",\"payload_on\":true,\"payload_off\":false," VALUE("exporter"), false, false, false },
	{ "binary_sensor", "signal", "ps5-signal",
	  "\"device_class\":\"connectivity\",\"entity_category\":\"diagnostic\",\"payload_on\":true,\"payload_off\":false," VALUE("signal"), false, false, false },
	{ "image", "game_icon", "Game cover", "\"content_type\":\"image/png\",\"icon\":\"mdi:image\"", false, false, false },
	{ "notify", "notify", "Notification",
	  "\"icon\":\"mdi:message-text\",\"command_template\":\"{{ {'message': value} | to_json(ensure_ascii=false) }}\"", false, false, false },
	{ "light", "led", "Console light",
	  "\"schema\":\"json\",\"supported_color_modes\":[\"rgb\"],\"brightness\":true,\"effect\":true,\"effect_list\":[\"System\",\"Temperature\",\"Blink\"],\"icon\":\"mdi:led-strip-variant\"", true, false, false },
	{ "switch", "temperature_led", "Temperature LED",
	  "\"icon\":\"mdi:thermometer-lines\",\"payload_on\":\"ON\",\"payload_off\":\"OFF\",\"state_on\":\"ON\",\"state_off\":\"OFF\",\"value_template\":\"{{ 'ON' if value_json.temperature_led else 'OFF' }}\"", true, false, false },
	{ "select", "beeper_volume", "Beeper volume",
	  "\"icon\":\"mdi:volume-medium\",\"options\":[\"High\",\"Medium\",\"Low\"],\"entity_category\":\"config\"," VALUE("beeper_volume"), true, false, false },
	{ "button", "beep", "Beep", "\"icon\":\"mdi:volume-high\",\"payload_press\":\"PRESS\"", true, false, false },
	{ "button", "blink", "Blink the light", "\"icon\":\"mdi:lightbulb-on\",\"payload_press\":\"PRESS\"", true, false, false },
	{ "select", "colour", "Light colour", "\"icon\":\"mdi:palette\",\"optimistic\":true", true, false, false },
	{ "button", "rest", "Rest mode", "\"icon\":\"mdi:power-sleep\",\"payload_press\":\"PRESS\"", false, true, false },
	{ "button", "power_off", "Power off", "\"icon\":\"mdi:power\",\"payload_press\":\"PRESS\"", false, true, false },
	{ "button", "close_game", "Close game", "\"icon\":\"mdi:stop-circle\",\"payload_press\":\"PRESS\"", false, true, false },
	{ "button", "start_game", "Start game", "\"icon\":\"mdi:play\",\"payload_press\":\"PRESS\"", false, false, false },
	/* Live events (ps5/<id>/event/<object>, not retained): events.c & media.c make them. */
	{ "event", "trophy", "Trophy",
	  "\"icon\":\"mdi:trophy\",\"event_types\":[\"bronze\",\"silver\",\"gold\",\"platinum\"]", false, false, false },
	{ "event", "download", "Download",
	  "\"icon\":\"mdi:download\",\"event_types\":[\"installed\",\"ready\",\"addon_ready\",\"update_added\",\"other\"]",
	  false, false, false },
	{ "event", "game", "Game started or stopped",
	  "\"icon\":\"mdi:gamepad-variant\",\"event_types\":[\"started\",\"stopped\"]", false, false, false },
	{ "event", "storage", "Storage job",
	  "\"icon\":\"mdi:harddisk\",\"event_types\":[\"completed\",\"failed\",\"cancelled\"]", false, false, false },
	{ "event", "media", "Media capture",
	  "\"icon\":\"mdi:camera\",\"event_types\":[\"screenshot\",\"video\"]", false, false, false },
};
#define ENTITY_COUNT ((int)(sizeof(ENTITIES) / sizeof(ENTITIES[0])))

static const struct {
	const char* name;
	int blue, white, amber;
} COLOURS[] = {
	{ "System", 0, 0, 0 },     { "Blue", 255, 0, 0 },      { "White", 0, 255, 0 },
	{ "Orange", 0, 0, 255 },   { "Purple", 255, 80, 200 }, { "Pink", 65, 10, 255 },
	{ "Off", 0, 0, 0 },
};
#define COLOUR_COUNT ((int)(sizeof(COLOURS) / sizeof(COLOURS[0])))

int discovery_count(void)
{
	return ENTITY_COUNT;
}

int discovery_colour_count(void)
{
	return COLOUR_COUNT;
}

const char* discovery_colour_name(int index)
{
	return index >= 0 && index < COLOUR_COUNT ? COLOURS[index].name : "";
}

void discovery_colour_levels(int index, int* blue, int* white, int* amber)
{
	*blue = *white = *amber = 0;
	if (index <= 0 || index >= COLOUR_COUNT) return;
	*blue = COLOURS[index].blue;
	*white = COLOURS[index].white;
	*amber = COLOURS[index].amber;
}

/* Text between JSON quotes: control characters dropped, quotes and backslashes escaped. A label value from
   Prometheus text arrives escaped already (\" and \\), which is valid JSON as it stands. */
static void add_text(Buf* b, const char* text, bool escaped)
{
	for (size_t i = 0; text[i]; i++) {
		unsigned char c = (unsigned char)text[i];
		if (c < 32) continue;
		if (escaped && c == '\\' && (text[i + 1] == '"' || text[i + 1] == '\\')) {
			buf_addf(b, "\\%c", text[i + 1]);
			i++;
			continue;
		}
		if (c == '"' || c == '\\') buf_addf(b, "\\%c", c);
		else buf_addf(b, "%c", c);
	}
}

/* The device and origin blocks every entity ends with, and the closing brace. */
static void add_device(Buf* b, const char* id, const readings* r, const char* version)
{
	buf_addf(b, "\"device\":{\"identifiers\":[\"ps5_%s\"],\"name\":\"PS5\",\"manufacturer\":\"Sony Interactive Entertainment\",", id);
	buf_addf(b, "\"model\":\"");
	add_text(b, r->model[0] ? r->model : "PlayStation 5", true);
	buf_addf(b, "\",\"sw_version\":\"");
	add_text(b, r->firmware, true);
	buf_addf(b, "\"},\"origin\":{\"name\":\"ps5-homeassistant\",\"sw\":\"%s\",\"url\":\"https://github.com/Marice/ps5-homeassistant\"}}",
	         version);
}

bool discovery_message(int index, const char* id, const readings* r, bool power_actions, const char* version, char* topic,
                       size_t topic_cap, Buf* b)
{
	if (index < 0 || index >= ENTITY_COUNT) return false;
	const entity* e = &ENTITIES[index];
	snprintf(topic, topic_cap, DISCOVERY_PREFIX "/%s/ps5_%s/%s/config", e->component, id, e->object);
	if (e->power && !power_actions) return true; /* an empty retained config removes the entity */
	buf_addf(b, "{\"name\":\"%s\",\"unique_id\":\"ps5_%s_%s\",\"object_id\":\"ps5_%s\",", e->name, id, e->object,
	         e->object);
	if (strcmp(e->component, "sensor") == 0 || strcmp(e->component, "binary_sensor") == 0)
		buf_addf(b, "\"state_topic\":\"ps5/%s/state\",", id);
	else if (strcmp(e->component, "event") == 0)
		buf_addf(b, "\"state_topic\":\"ps5/%s/event/%s\",", id, e->object);
	else if (strcmp(e->component, "image") == 0)
		buf_addf(b, "\"image_topic\":\"ps5/%s/%s\",", id, e->object);
	else if (strcmp(e->component, "light") == 0)
		buf_addf(b, "\"state_topic\":\"ps5/%s/led/state\",\"command_topic\":\"ps5/%s/command/%s\",", id, id, e->object);
	else if (strcmp(e->component, "switch") == 0 || strcmp(e->object, "beeper_volume") == 0)
		buf_addf(b, "\"state_topic\":\"ps5/%s/state\",\"command_topic\":\"ps5/%s/command/%s\",", id, id, e->object);
	else
		buf_addf(b, "\"command_topic\":\"ps5/%s/command/%s\",", id, e->object);
	if (strcmp(e->component, "select") == 0 && strcmp(e->object, "colour") == 0) {
		buf_addf(b, "\"options\":[");
		for (int i = 0; i < COLOUR_COUNT; i++) buf_addf(b, "%s\"%s\"", i ? "," : "", COLOURS[i].name);
		buf_addf(b, "],");
	}
	if (e->keeps_value) {
		buf_addf(b, "%s,", e->members);
	} else {
		buf_addf(b, "\"availability\":[{\"topic\":\"ps5/%s/availability\"}", id);
		if (e->needs_signal) buf_addf(b, ",{\"topic\":\"ps5/%s/signal\"}", id);
		buf_addf(b, "],\"availability_mode\":\"all\",%s,", e->members);
	}
	add_device(b, id, r, version);
	return true;
}

void discovery_payload_topic(const char* object, int kind, const char* id, char* topic, size_t topic_cap)
{
	snprintf(topic, topic_cap, DISCOVERY_PREFIX "/%s/ps5_%s/%s%s/config", kind == DISCOVERY_PAYLOAD_STATUS ? "binary_sensor" : "button",
	         id, kind == DISCOVERY_PAYLOAD_STATUS ? "" : "start_", object);
}

bool discovery_payload_message(const chain_payload* p, int kind, const char* id, const readings* r, const char* version,
                               char* topic, size_t topic_cap, Buf* b)
{
	if (kind == DISCOVERY_PAYLOAD_START && !p->can_start) return false;
	discovery_payload_topic(p->object, kind, id, topic, topic_cap);
	const char* prefix = kind == DISCOVERY_PAYLOAD_STATUS ? "" : "start_";
	buf_addf(b, "{\"name\":\"%s", kind == DISCOVERY_PAYLOAD_STATUS ? "" : "Start ");
	add_text(b, p->name, false);
	buf_addf(b, "\",\"unique_id\":\"ps5_%s_%s%s\",\"object_id\":\"ps5_%s%s\",", id, prefix, p->object, prefix, p->object);
	if (kind == DISCOVERY_PAYLOAD_STATUS) {
		/* null (the process table unread, or no process matches the name) shows as Unknown. */
		buf_addf(b, "\"state_topic\":\"ps5/%s/payloads\",\"device_class\":\"running\",\"entity_category\":\"diagnostic\","
		            "\"payload_on\":true,\"payload_off\":false,\"value_template\":\"{{ value_json.%s }}\",",
		         id, p->object);
	} else {
		buf_addf(b, "\"command_topic\":\"ps5/%s/command/start/%s\",\"payload_press\":\"PRESS\",\"icon\":\"mdi:play-circle\","
		            "\"entity_category\":\"config\",",
		         id, p->object);
	}
	buf_addf(b, "\"availability\":[{\"topic\":\"ps5/%s/availability\"}],", id);
	add_device(b, id, r, version);
	return true;
}

void discovery_payload_state(const chain_payload* payloads, const int* running, int count, Buf* b)
{
	buf_addf(b, "{");
	for (int i = 0; i < count; i++)
		buf_addf(b, "%s\"%s\":%s", i ? "," : "", payloads[i].object,
		         running[i] < 0 ? "null" : running[i] ? "true" : "false");
	buf_addf(b, "}");
}

/* An option of the game select: "Name (TITLEID)". */
static void add_game_option(Buf* b, const game_entry* g)
{
	buf_addf(b, "\"");
	add_text(b, g->name, false);
	buf_addf(b, " (%s)\"", g->title_id);
}

bool discovery_games_message(const game_entry* games, int count, const char* id, const readings* r, const char* version,
                             char* topic, size_t topic_cap, Buf* b)
{
	snprintf(topic, topic_cap, DISCOVERY_PREFIX "/select/ps5_%s/game_select/config", id);
	if (count <= 0) return true; /* no titles: an empty retained config removes the select */
	buf_addf(b, "{\"name\":\"Game to start\",\"unique_id\":\"ps5_%s_game_select\",\"object_id\":\"ps5_game_select\","
	            "\"command_topic\":\"ps5/%s/command/game_select\",\"optimistic\":true,\"icon\":\"mdi:gamepad-square\",\"options\":[",
	         id, id);
	for (int i = 0; i < count; i++) {
		if (i) buf_addf(b, ",");
		add_game_option(b, &games[i]);
	}
	buf_addf(b, "],\"availability\":[{\"topic\":\"ps5/%s/availability\"}],", id);
	add_device(b, id, r, version);
	return true;
}

bool discovery_game_from_option(const char* option, char* title_id, size_t cap)
{
	size_t n = strlen(option);
	if (n < 4 || option[n - 1] != ')') return false;
	const char* open = strrchr(option, '(');
	if (!open) return false;
	size_t len = (size_t)(option + n - 1 - (open + 1));
	if (len < 4 || len >= cap) return false;
	for (size_t i = 0; i < len; i++) {
		char c = open[1 + i];
		if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
	}
	memcpy(title_id, open + 1, len);
	title_id[len] = 0;
	return true;
}

static void add_reading(Buf* b, const char* key, const reading* r, int decimals)
{
	if (r->have) buf_addf(b, "\"%s\":%.*f,", key, decimals, r->value);
	else buf_addf(b, "\"%s\":null,", key);
}

static int clamp255(int v)
{
	return v < 0 ? 0 : v > 255 ? 255 : v;
}

void discovery_rgb_to_led(int r, int g, int b, int brightness, int* blue, int* white, int* amber)
{
	r = clamp255(r);
	g = clamp255(g);
	b = clamp255(b);
	brightness = clamp255(brightness);
	int w = r < g ? (r < b ? r : b) : (g < b ? g : b);
	int warm = (r > g ? r : g) - w;
	int bl = b - w;
	*white = clamp255((w * brightness + 127) / 255);
	*amber = clamp255((warm * brightness + 127) / 255);
	*blue = clamp255((bl * brightness + 127) / 255);
}

void discovery_led_state(const readings* r, Buf* b)
{
	if (!r->signal) {
		buf_addf(b, "{\"state\":\"OFF\"}");
		return;
	}
	if (r->signal_temp_led) {
		buf_addf(b, "{\"state\":\"ON\",\"effect\":\"Temperature\"}");
		return;
	}
	if (!r->signal_led_held) {
		buf_addf(b, "{\"state\":\"ON\",\"effect\":\"System\"}");
		return;
	}
	if (r->signal_blue == 0 && r->signal_white == 0 && r->signal_amber == 0) {
		buf_addf(b, "{\"state\":\"OFF\"}");
		return;
	}
	int red = clamp255(r->signal_white + r->signal_amber);
	int green = clamp255(r->signal_white + r->signal_amber / 2);
	int blue = clamp255(r->signal_white + r->signal_blue);
	int bri = red > green ? (red > blue ? red : blue) : (green > blue ? green : blue);
	if (bri == 0) bri = 255;
	buf_addf(b, "{\"state\":\"ON\",\"color_mode\":\"rgb\",\"brightness\":%d,\"color\":{\"r\":%d,\"g\":%d,\"b\":%d}}",
	         bri, red, green, blue);
}

static void add_nullable_bool(Buf* b, const char* key, bool have, bool val)
{
	if (have) buf_addf(b, "\"%s\":%s,", key, val ? "true" : "false");
	else buf_addf(b, "\"%s\":null,", key);
}

static void add_nullable_text(Buf* b, const char* key, const char* val, bool escaped)
{
	if (val && val[0]) {
		buf_addf(b, "\"%s\":\"", key);
		add_text(b, val, escaped);
		buf_addf(b, "\",");
	} else {
		buf_addf(b, "\"%s\":null,", key);
	}
}

void discovery_state(const readings* r, Buf* b)
{
	buf_addf(b, "{");
	add_reading(b, "temperature", &r->temperature, 0);
	add_reading(b, "cpu_temperature", &r->cpu_temperature, 0);
	add_reading(b, "soc_temperature", &r->soc_temperature, 0);
	add_reading(b, "power", &r->power, 1);
	add_reading(b, "gpu_power", &r->gpu_power, 1);
	add_reading(b, "fan", &r->fan, 0);
	add_reading(b, "cpu_load", &r->cpu_load, 0);
	add_reading(b, "gpu_clock", &r->gpu_clock, 0);
	add_reading(b, "fps", &r->fps, 0);
	add_reading(b, "fps_min", &r->fps_min, 0);
	add_reading(b, "frametime", &r->frametime, 2);
	add_reading(b, "uptime", &r->uptime, 0);
	add_reading(b, "operating_hours", &r->operating_hours, 1);
	add_reading(b, "power_cycles", &r->power_cycles, 0);
	add_reading(b, "wifi_rssi", &r->wifi_rssi, 0);
	add_reading(b, "game_session", &r->game_session, 0);
	add_reading(b, "storage_progress", &r->storage_progress, 1);
	const struct {
		const char* key;
		const reading* bytes;
		int decimals;
	} sizes[] = {
		{ "direct_memory_free", &r->direct_memory_free, 2 },
		{ "wired_memory", &r->wired_memory, 2 },
		{ "free_space", &r->free_space, 1 },
		{ "free_m2", &r->free_m2, 1 },
		{ "free_ext", &r->free_ext, 1 },
		{ "free_usb", &r->free_usb, 1 },
		{ "free_usb1", &r->free_usb1, 1 },
	};
	for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
		reading gigabytes = *sizes[i].bytes;
		gigabytes.value /= 1e9;
		add_reading(b, sizes[i].key, &gigabytes, sizes[i].decimals);
	}
	/* The game: its name when ShadowMountPlus or app.db knows it, else the title ID; null when none runs. */
	if (r->game_running && r->game_id[0]) {
		buf_addf(b, "\"game\":\"");
		add_text(b, r->game_name[0] ? r->game_name : r->game_id, true);
		buf_addf(b, "\",\"game_id\":\"");
		add_text(b, r->game_id, true);
		buf_addf(b, "\",");
	} else {
		buf_addf(b, "\"game\":null,\"game_id\":null,");
	}
	add_nullable_text(b, "active_user", r->active_user, true);
	add_nullable_text(b, "net_device", r->net_device, true);
	add_nullable_text(b, "ip_address", r->address, false);
	add_nullable_text(b, "exporter_status", r->exporter ? (r->failed_collectors[0] ? r->failed_collectors : "ok") : "", false);
	add_nullable_text(b, "events_status", r->events_status[0] ? r->events_status : "ok", false);
	static const char* const VOLUMES[3] = { "High", "Medium", "Low" };
	add_nullable_text(b, "beeper_volume",
	                  r->signal && r->signal_beeper_volume >= 0 && r->signal_beeper_volume <= 2
	                      ? VOLUMES[r->signal_beeper_volume]
	                      : "",
	                  false);
	add_nullable_bool(b, "usb_power", r->have_usb_power, r->usb_power);
	add_nullable_bool(b, "disc_drive_power", r->have_disc_power, r->disc_power);
	buf_addf(b, "\"storage_active\":%s,\"thermal_alert\":%s,\"temperature_led\":%s,",
	         r->storage_active ? "true" : "false", r->thermal_alert ? "true" : "false",
	         r->signal && r->signal_temp_led ? "true" : "false");
	buf_addf(b, "\"game_running\":%s,\"exporter\":%s,\"signal\":%s}", r->game_running ? "true" : "false",
	         r->exporter ? "true" : "false", r->signal ? "true" : "false");
}

/* Strict RFC 3629 UTF-8 without control characters other than newline (rejects overlongs, surrogates, > U+10FFFF). */
static bool valid_text(const unsigned char* s, size_t len)
{
	for (size_t i = 0; i < len;) {
		unsigned char c = s[i];
		if (c < 0x80) {
			if ((c < 32 && c != '\n') || c == 127) return false;
			i++;
			continue;
		}
		if (c >= 0xc2 && c <= 0xdf) {
			if (i + 2 > len || (s[i + 1] & 0xc0) != 0x80) return false;
			i += 2;
		} else if (c >= 0xe0 && c <= 0xef) {
			if (i + 3 > len || (s[i + 1] & 0xc0) != 0x80 || (s[i + 2] & 0xc0) != 0x80) return false;
			if (c == 0xe0 && s[i + 1] < 0xa0) return false; /* overlong */
			if (c == 0xed && s[i + 1] >= 0xa0) return false; /* UTF-16 surrogates U+D800..U+DFFF */
			i += 3;
		} else if (c >= 0xf0 && c <= 0xf4) {
			if (i + 4 > len || (s[i + 1] & 0xc0) != 0x80 || (s[i + 2] & 0xc0) != 0x80 || (s[i + 3] & 0xc0) != 0x80)
				return false;
			if (c == 0xf0 && s[i + 1] < 0x90) return false; /* overlong */
			if (c == 0xf4 && s[i + 1] >= 0x90) return false; /* > U+10FFFF */
			i += 4;
		} else {
			return false;
		}
	}
	return true;
}

/* A JSON string member's text with the common escapes decoded (\\" \\\\ \\n \\/, \\t as a space, \\r dropped; \\u is
   refused), validated. */
static bool take_text(const json_node* n, char* out, size_t cap)
{
	if (n->type != JSON_STRING) return false;
	size_t j = 0;
	for (size_t i = 0; i < n->length; i++) {
		char c = n->text[i];
		if (c == '\\') {
			if (++i >= n->length) return false;
			char e = n->text[i];
			if (e == 'r') continue;
			c = e == 'n' ? '\n' : e == 't' ? ' ' : (e == '"' || e == '\\' || e == '/') ? e : 0;
			if (c == 0) return false;
		}
		if (j + 1 >= cap) return false;
		out[j++] = c;
	}
	out[j] = 0;
	return valid_text((const unsigned char*)out, j);
}

command discovery_command(const char* id, const char* topic, size_t topic_len, const unsigned char* payload,
                          size_t payload_len)
{
	command c;
	memset(&c, 0, sizeof(c));
	char prefix[64];
	int n = snprintf(prefix, sizeof(prefix), "ps5/%s/command/", id);
	if (n <= 0 || (size_t)n >= topic_len || strncmp(topic, prefix, (size_t)n) != 0) return c;
	const char* action = topic + n;
	size_t action_len = topic_len - (size_t)n;
#define ACTION(text) (action_len == strlen(text) && strncmp(action, text, action_len) == 0)
	if (ACTION("notify")) {
		/* {"message": ...} from Home Assistant's command template; a direct publisher may add "title" or send plain
		   text. */
		if (payload_len > 0 && payload[0] == '{') {
			static json_document doc;
			if (!json_parse(&doc, (const char*)payload, payload_len) || doc.nodes[0].type != JSON_OBJECT) return c;
			const json_node* message = json_member(&doc, &doc.nodes[0], "message");
			const json_node* title = json_member(&doc, &doc.nodes[0], "title");
			if (message == NULL || !take_text(message, c.text, sizeof(c.text))) return c;
			if (title != NULL && title->type != JSON_NULL && !take_text(title, c.title, sizeof(c.title))) return c;
		} else {
			if (payload_len == 0 || payload_len >= sizeof(c.text) || !valid_text(payload, payload_len)) return c;
			memcpy(c.text, payload, payload_len);
			c.text[payload_len] = 0;
		}
		if (c.text[0] == 0) return c;
		c.kind = COMMAND_NOTIFY;
	} else if (ACTION("rest") || ACTION("power_off") || ACTION("close_game")) {
		/* Home Assistant's button sends PRESS; anything else is not a press. */
		if (payload_len == 5 && memcmp(payload, "PRESS", 5) == 0)
			c.kind = ACTION("rest") ? COMMAND_REST : ACTION("power_off") ? COMMAND_POWER_OFF : COMMAND_CLOSE_GAME;
	} else if (ACTION("led")) {
		static json_document doc;
		if (!json_parse(&doc, (const char*)payload, payload_len) || doc.nodes[0].type != JSON_OBJECT) return c;
		const json_node* root = &doc.nodes[0];
		const json_node* state = json_member(&doc, root, "state");
		if (!state || state->type != JSON_STRING) return c;
		if (state->length == 3 && memcmp(state->text, "OFF", 3) == 0) {
			c.kind = COMMAND_LED;
			c.flag = false;
			return c;
		}
		if (!(state->length == 2 && memcmp(state->text, "ON", 2) == 0)) return c;
		c.flag = true;
		const json_node* eff = json_member(&doc, root, "effect");
		if (eff) {
			if (eff->type != JSON_STRING) return c;
			if (eff->length == 6 && memcmp(eff->text, "System", 6) == 0) c.led_effect = LED_EFFECT_SYSTEM;
			else if (eff->length == 11 && memcmp(eff->text, "Temperature", 11) == 0) c.led_effect = LED_EFFECT_TEMPERATURE;
			else if (eff->length == 5 && memcmp(eff->text, "Blink", 5) == 0) c.led_effect = LED_EFFECT_BLINK;
			else return c;
			c.kind = COMMAND_LED;
			return c;
		}
		int bri = 255;
		const json_node* bn = json_member(&doc, root, "brightness");
		if (bn) {
			if (bn->type != JSON_NUMBER || bn->number < 0 || bn->number > 255) return c;
			bri = (int)bn->number;
			c.led_has_color = true;
		}
		int r_val = 255, g_val = 255, b_val = 255;
		const json_node* col = json_member(&doc, root, "color");
		if (col) {
			if (col->type != JSON_OBJECT) return c;
			const json_node* rn = json_member(&doc, col, "r");
			const json_node* gn = json_member(&doc, col, "g");
			const json_node* bln = json_member(&doc, col, "b");
			if (!rn || !gn || !bln || rn->type != JSON_NUMBER || gn->type != JSON_NUMBER || bln->type != JSON_NUMBER ||
			    rn->number < 0 || rn->number > 255 || gn->number < 0 || gn->number > 255 || bln->number < 0 || bln->number > 255)
				return c;
			r_val = (int)rn->number;
			g_val = (int)gn->number;
			b_val = (int)bln->number;
			c.led_has_color = true;
		}
		if (c.led_has_color) discovery_rgb_to_led(r_val, g_val, b_val, bri, &c.blue, &c.white, &c.amber);
		else c.led_effect = LED_EFFECT_SYSTEM;
		c.kind = COMMAND_LED;
	} else if (ACTION("temperature_led")) {
		if (payload_len == 2 && memcmp(payload, "ON", 2) == 0) {
			c.kind = COMMAND_TEMP_LED;
			c.flag = true;
		} else if (payload_len == 3 && memcmp(payload, "OFF", 3) == 0) {
			c.kind = COMMAND_TEMP_LED;
			c.flag = false;
		}
	} else if (ACTION("beeper_volume")) {
		if (payload_len == 4 && memcmp(payload, "High", 4) == 0) {
			c.kind = COMMAND_BEEPER_VOLUME;
			c.volume = 0;
		} else if (payload_len == 6 && memcmp(payload, "Medium", 6) == 0) {
			c.kind = COMMAND_BEEPER_VOLUME;
			c.volume = 1;
		} else if (payload_len == 3 && memcmp(payload, "Low", 3) == 0) {
			c.kind = COMMAND_BEEPER_VOLUME;
			c.volume = 2;
		}
	} else if (ACTION("start_game")) {
		if (payload_len == 5 && memcmp(payload, "PRESS", 5) == 0) c.kind = COMMAND_START_GAME;
	} else if (ACTION("game_select")) {
		/* The chosen option, "Name (TITLEID)": only its title ID is kept. */
		char option[257];
		if (payload_len == 0 || payload_len >= sizeof(option) || !valid_text(payload, payload_len)) return c;
		memcpy(option, payload, payload_len);
		option[payload_len] = 0;
		if (discovery_game_from_option(option, c.text, sizeof(c.text))) c.kind = COMMAND_SELECT_GAME;
	} else if (action_len > 6 && strncmp(action, "start/", 6) == 0) {
		/* start/<object>: a payload of the boot chain; main checks the object against the chain. */
		size_t len = action_len - 6;
		if (len >= sizeof(c.text) || payload_len != 5 || memcmp(payload, "PRESS", 5) != 0) return c;
		for (size_t i = 0; i < len; i++) {
			char ch = action[6 + i];
			if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_')) return c;
		}
		memcpy(c.text, action + 6, len);
		c.text[len] = 0;
		c.kind = COMMAND_START_PAYLOAD;
	} else if (ACTION("beep")) {
		c.kind = COMMAND_BEEP;
	} else if (ACTION("blink")) {
		c.kind = COMMAND_BLINK;
	} else if (ACTION("colour")) {
		for (int i = 0; i < COLOUR_COUNT; i++) {
			if (strlen(COLOURS[i].name) == payload_len && memcmp(COLOURS[i].name, payload, payload_len) == 0) {
				c.kind = COMMAND_COLOUR;
				c.colour = i;
			}
		}
	}
#undef ACTION
	return c;
}
