#include "chain.h"
#include "json.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

void chain_key(const char* file, char* key, size_t cap)
{
	const char* base = strrchr(file, '/');
	base = base ? base + 1 : file;
	size_t n = strlen(base);
	if (n >= 4 && strcasecmp(base + n - 4, ".elf") == 0) n -= 4;
	/* Strip pldmgr repo source hash suffix (@abcd1234). */
	const char* at = memchr(base, '@', n);
	if (at) n = (size_t)(at - base);
	size_t end = 0;
	for (; end < n; end++) {
		char c = base[end];
		if (c == '_') break;
		if (c == '-' && end + 1 < n &&
		    (isdigit((unsigned char)base[end + 1]) ||
		     ((base[end + 1] == 'v' || base[end + 1] == 'V') && end + 2 < n && isdigit((unsigned char)base[end + 2]))))
			break;
	}
	size_t k = 0;
	for (size_t i = 0; i < end && k + 1 < cap; i++) key[k++] = (char)tolower((unsigned char)base[i]);
	if (cap > 0) key[k] = 0;
}

/* Lower case, without .elf. */
static void process_stem(const char* name, char* out, size_t cap)
{
	size_t n = strlen(name);
	if (n >= 4 && strcasecmp(name + n - 4, ".elf") == 0) n -= 4;
	size_t k = 0;
	for (size_t i = 0; i < n && k + 1 < cap; i++) out[k++] = (char)tolower((unsigned char)name[i]);
	out[k] = 0;
}

/* The process name is the key, or starts with it followed by a separator ("etahen critical ser"). */
static bool belongs(const char* stem, const char* key)
{
	size_t n = strlen(key);
	if (n == 0 || strncmp(stem, key, n) != 0) return false;
	char next = stem[n];
	return next == 0 || next == ' ' || next == '_' || next == '-' || next == '.';
}

int chain_running(const chain_payload* p, const char (*processes)[20], int count)
{
	if (count <= 0) return -1;
	/* A process name has at most 19 characters: ps5-homeassistant names itself ps5-hass.elf. */
	const char* alias = strcmp(p->key, "ps5-homeassistant") == 0 ? "ps5-hass" : NULL;
	char stem[24];
	for (int i = 0; i < count; i++) {
		process_stem(processes[i], stem, sizeof(stem));
		if (belongs(stem, p->key) || (alias && belongs(stem, alias))) return 1;
	}
	return 0;
}

static bool starts_with(const char* text, const char* prefix)
{
	return strncmp(text, prefix, strlen(prefix)) == 0;
}

static bool is_pldmgr_key(const char* line)
{
	return (starts_with(line, "local/") || starts_with(line, "repo/")) && strstr(line, "..") == NULL;
}

bool chain_resolve_pldmgr_slot(const char* base_dir, const char* slot_key, char* path_out, size_t path_cap,
                               char* file_out, size_t file_cap)
{
	if (!base_dir || !slot_key || !is_pldmgr_key(slot_key)) return false;
	char slot_dir[CHAIN_PATH_MAX];
	if (snprintf(slot_dir, sizeof(slot_dir), "%s/%s", base_dir, slot_key) >= (int)sizeof(slot_dir)) return false;

	/* Prefer meta.json "filename" if present (matches pldmgr's slot.c). */
	char meta_path[CHAIN_PATH_MAX + 16];
	snprintf(meta_path, sizeof(meta_path), "%s/meta.json", slot_dir);
	FILE* mf = fopen(meta_path, "rb");
	if (mf) {
		char buf[4096];
		size_t n = fread(buf, 1, sizeof(buf) - 1, mf);
		fclose(mf);
		buf[n] = 0;
		static json_document doc;
		if (json_parse(&doc, buf, n) && doc.nodes[0].type == JSON_OBJECT) {
			const json_node* fn = json_member(&doc, &doc.nodes[0], "filename");
			if (fn && fn->type == JSON_STRING && fn->length > 0 && fn->length < 128 &&
			    memchr(fn->text, '/', fn->length) == NULL) {
				char fname[128];
				memcpy(fname, fn->text, fn->length);
				fname[fn->length] = 0;
				char full[CHAIN_PATH_MAX];
				struct stat st;
				if (snprintf(full, sizeof(full), "%s/%s", slot_dir, fname) < (int)sizeof(full) &&
				    stat(full, &st) == 0 && S_ISREG(st.st_mode)) {
					snprintf(path_out, path_cap, "%s", full);
					snprintf(file_out, file_cap, "%s", fname);
					return true;
				}
			}
		}
	}

	/* Fallback: pick the first .elf file in the slot directory. */
	DIR* d = opendir(slot_dir);
	if (!d) return false;
	struct dirent* e;
	bool found = false;
	while ((e = readdir(d)) != NULL) {
		size_t len = strlen(e->d_name);
		if (len < 5 || strcasecmp(e->d_name + len - 4, ".elf") != 0) continue;
		char full[CHAIN_PATH_MAX];
		struct stat st;
		if (snprintf(full, sizeof(full), "%s/%s", slot_dir, e->d_name) < (int)sizeof(full) &&
		    stat(full, &st) == 0 && S_ISREG(st.st_mode)) {
			snprintf(path_out, path_cap, "%s", full);
			snprintf(file_out, file_cap, "%s", e->d_name);
			found = true;
			break;
		}
	}
	closedir(d);
	return found;
}

static bool add_entry(const char* full_path, const char* display_file, chain_payload* out, int* count, int cap)
{
	if (*count >= cap) return false;
	chain_payload* p = &out[*count];
	memset(p, 0, sizeof(*p));
	if (snprintf(p->path, sizeof(p->path), "%s", full_path) >= (int)sizeof(p->path)) return false;
	chain_key(display_file, p->key, sizeof(p->key));
	if (p->key[0] == 0) return false;
	for (int i = 0; i < *count; i++)
		if (strcmp(out[i].key, p->key) == 0) return false;
	const char* base = strrchr(display_file, '/');
	base = base ? base + 1 : display_file;
	snprintf(p->name, sizeof(p->name), "%.*s", (int)(sizeof(p->name) - 1), base);
	size_t len = strlen(p->name);
	if (len >= 4 && strcasecmp(p->name + len - 4, ".elf") == 0) p->name[len - 4] = 0;
	char* at = strchr(p->name, '@');
	if (at) *at = 0;
	snprintf(p->object, sizeof(p->object), "payload_%s", p->key);
	for (char* c = p->object; *c; c++)
		if (!isalnum((unsigned char)*c) && *c != '_') *c = '_';
	p->can_start = !starts_with(p->key, "etahen") && !starts_with(p->key, "kstuff") &&
	               strcmp(p->key, "ps5-homeassistant") != 0 && strcmp(p->key, "pldmgr") != 0;
	(*count)++;
	return true;
}

int chain_parse(const char* text, size_t length, const char* dir, chain_payload* out, int cap)
{
	int count = 0;
	size_t start = 0;
	while (start < length && count < cap) {
		size_t end = start;
		while (end < length && text[end] != '\n') end++;
		char line[CHAIN_PATH_MAX];
		size_t n = end - start < sizeof(line) - 1 ? end - start : sizeof(line) - 1;
		memcpy(line, text + start, n);
		line[n] = 0;
		start = end + 1;
		/* As ps5-autoloader reads a line: a comment ends it, then trailing \r, spaces and tabs go. */
		char* hash = strchr(line, '#');
		if (hash) *hash = 0;
		n = strlen(line);
		while (n > 0 && (line[n - 1] == '\r' || line[n - 1] == ' ' || line[n - 1] == '\t')) line[--n] = 0;
		const char* s = line;
		while (*s == ' ' || *s == '\t') s++;
		if (*s == 0 || *s == '!' || *s == '@') continue;

		char resolved[CHAIN_PATH_MAX];
		char display[128];
		if (is_pldmgr_key(s)) {
			/* pldmgr slot entry: "local/ps5-homeassistant" or "repo/etahen@abcd1234". */
			char payloads_dir[CHAIN_PATH_MAX];
			snprintf(payloads_dir, sizeof(payloads_dir), "%s/payloads", dir);
			if (!chain_resolve_pldmgr_slot(payloads_dir, s, resolved, sizeof(resolved), display, sizeof(display)) &&
			    !chain_resolve_pldmgr_slot(dir, s, resolved, sizeof(resolved), display, sizeof(display))) {
				/* Still track status even if the slot path wasn't resolved on host/console. */
				if (snprintf(resolved, sizeof(resolved), "%s/%s", dir, s) >= (int)sizeof(resolved)) continue;
				const char* slash = strchr(s, '/');
				const char* name = slash ? slash + 1 : s;
				snprintf(display, sizeof(display), "%.*s", (int)(sizeof(display) - 1), name);
			}
			add_entry(resolved, display, out, &count, cap);
			continue;
		}
		if (s[0] == '/') snprintf(resolved, sizeof(resolved), "%s", s);
		else if (snprintf(resolved, sizeof(resolved), "%s/%s", dir, s) >= (int)sizeof(resolved)) continue;
		add_entry(resolved, s, out, &count, cap);
	}
	return count;
}

int chain_scan_pldmgr(const char* base_dir, chain_payload* out, int cap)
{
	int count = 0;
	static const char* const KINDS[2] = { "local", "repo" };
	for (int k = 0; k < 2 && count < cap; k++) {
		char parent[CHAIN_PATH_MAX];
		if (snprintf(parent, sizeof(parent), "%s/%s", base_dir, KINDS[k]) >= (int)sizeof(parent)) continue;
		DIR* d = opendir(parent);
		if (!d) continue;
		struct dirent* e;
		while ((e = readdir(d)) != NULL && count < cap) {
			if (e->d_name[0] == '.') continue;
			char slot_key[160];
			if (snprintf(slot_key, sizeof(slot_key), "%s/%s", KINDS[k], e->d_name) >= (int)sizeof(slot_key)) continue;
			char resolved[CHAIN_PATH_MAX], display[128];
			if (chain_resolve_pldmgr_slot(base_dir, slot_key, resolved, sizeof(resolved), display, sizeof(display)))
				add_entry(resolved, display, out, &count, cap);
		}
		closedir(d);
	}
	return count;
}

bool chain_locate(char* path, size_t path_cap, char* dir, size_t dir_cap)
{
	struct stat st;
	for (int i = 0; i <= 8; i++) {
		char folder[64];
		if (i < 8) snprintf(folder, sizeof(folder), "/mnt/usb%d/ps5_autoloader", i);
		else snprintf(folder, sizeof(folder), "/data/ps5_autoloader");
		snprintf(path, path_cap, "%s/autoload.txt", folder);
		if (stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
			snprintf(dir, dir_cap, "%s", folder);
			return true;
		}
	}
	/* Fallback to pldmgr autoload.txt / favorites.txt. */
	static const char* const PLDMGR_LISTS[2] = { "/data/pldmgr/autoload.txt", "/data/pldmgr/favorites.txt" };
	for (int i = 0; i < 2; i++) {
		if (stat(PLDMGR_LISTS[i], &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0) {
			snprintf(path, path_cap, "%s", PLDMGR_LISTS[i]);
			snprintf(dir, dir_cap, "/data/pldmgr");
			return true;
		}
	}
	path[0] = 0;
	dir[0] = 0;
	return false;
}
