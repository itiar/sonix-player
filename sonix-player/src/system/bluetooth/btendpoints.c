#include "btendpoints.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// One directory per adapter, each with cache/<address of the device>.
#ifndef BLUEZ_STORAGE_DIR
#define BLUEZ_STORAGE_DIR "/usr/data/bluetooth"
#endif

#define ENDPOINTS_GROUP "[Endpoints]"

// A cache file is a name and the service records, a few kilobytes. Anything
// past this is not one.
#define CACHE_FILE_MAX (256 * 1024)

#define ADDRESS_LEN 17

static bool is_address(const char *s) {
	if (strlen(s) != ADDRESS_LEN) {
		return false;
	}
	for (int i = 0; i < ADDRESS_LEN; i++) {
		if (i % 3 == 2 ? s[i] != ':' : !isxdigit((unsigned char)s[i])) {
			return false;
		}
	}
	return true;
}

static char *read_file(const char *path, size_t *size) {
	FILE *f = fopen(path, "rb");
	if (!f) {
		return NULL;
	}
	struct stat st;
	char *text = NULL;
	if (fstat(fileno(f), &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= CACHE_FILE_MAX) {
		text = malloc((size_t)st.st_size + 1);
	}
	if (text) {
		*size = fread(text, 1, (size_t)st.st_size, f);
		text[*size] = '\0';
		if (*size != (size_t)st.st_size) {
			free(text);
			text = NULL;
		}
	}
	fclose(f);
	return text;
}

// Takes the group out of `text`, from its header to the next one. Returns the
// new length.
static size_t cut_group(char *text, size_t size) {
	size_t out = 0;
	bool cutting = false;
	for (size_t at = 0; at < size;) {
		const char *nl = memchr(text + at, '\n', size - at);
		size_t len = nl ? (size_t)(nl - (text + at)) + 1 : size - at;
		if (text[at] == '[') {
			cutting = strncmp(text + at, ENDPOINTS_GROUP, strlen(ENDPOINTS_GROUP)) == 0;
		}
		if (!cutting) {
			memmove(text + out, text + at, len);
			out += len;
		}
		at += len;
	}
	return out;
}

// Through a second file and a rename, so bluetoothd never reads half of one.
static bool write_file(const char *path, const char *text, size_t size) {
	char tmp[320];
	if (snprintf(tmp, sizeof(tmp), "%s.new", path) >= (int)sizeof(tmp)) {
		return false;
	}
	FILE *f = fopen(tmp, "wb");
	if (!f) {
		return false;
	}
	bool ok = fwrite(text, 1, size, f) == size;
	ok = fflush(f) == 0 && ok;
	ok = fchmod(fileno(f), S_IRUSR | S_IWUSR) == 0 && ok;
	ok = fsync(fileno(f)) == 0 && ok;
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
		return false;
	}
	return true;
}

static bool clear_file(const char *path, const char *mac) {
	size_t size = 0;
	char *text = read_file(path, &size);
	if (!text) {
		return false;
	}
	size_t left = cut_group(text, size);
	bool cleared = false;
	if (left != size) {
		cleared = write_file(path, text, left);
		if (cleared) {
			fprintf(stderr, "bluetooth: dropped the remembered audio endpoints of %s\n", mac);
		} else {
			fprintf(stderr, "bluetooth: could not rewrite %s: %s\n", path, strerror(errno));
		}
	}
	free(text);
	return cleared;
}

bool btendpoints_clear(const char *mac) {
	if (!mac || !is_address(mac)) {
		return false;
	}
	char name[ADDRESS_LEN + 1]; // bluez names the file in capitals
	for (int i = 0; i <= ADDRESS_LEN; i++) {
		name[i] = (char)toupper((unsigned char)mac[i]);
	}

	DIR *dir = opendir(BLUEZ_STORAGE_DIR);
	if (!dir) {
		return false;
	}
	bool cleared = false;
	struct dirent *entry;
	while ((entry = readdir(dir))) {
		if (!is_address(entry->d_name)) {
			continue;
		}
		char path[256];
		snprintf(path, sizeof(path), "%s/%.17s/cache/%s", BLUEZ_STORAGE_DIR, entry->d_name, name);
		cleared = clear_file(path, name) || cleared;
	}
	closedir(dir);
	return cleared;
}
