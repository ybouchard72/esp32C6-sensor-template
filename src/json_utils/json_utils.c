#include "json_utils.h"
#include <string.h>
#include <stdlib.h>

// Returns pointer to the value part after "key": in the JSON string,
// or NULL if the key is not found. Matches exact quoted key names only.
static const char *value_of(const char *json, const char *key)
{
    size_t klen = strlen(key);
    const char *p = json;

    while (*p) {
        // Look for opening quote
        if (*p != '"') { p++; continue; }

        // Check if p[1..klen] matches key and is terminated by '"'
        if (strncmp(p + 1, key, klen) == 0 && p[1 + klen] == '"') {
            const char *after = p + 1 + klen + 1; // past closing '"'
            while (*after == ' ' || *after == '\t') after++;
            if (*after == ':') {
                after++;
                while (*after == ' ' || *after == '\t') after++;
                return after;
            }
        }
        p++;
    }
    return NULL;
}

static bool extract_string(const char *val, char *out, size_t out_sz)
{
    if (!val || *val != '"') return false;
    val++; // skip opening quote

    size_t i = 0;
    while (*val && *val != '"' && i < out_sz - 1) {
        if (*val == '\\') {
            val++; // skip backslash — copy the next char as-is (good enough for URLs)
            if (!*val) break;
        }
        out[i++] = *val++;
    }
    out[i] = '\0';
    return i > 0;
}

bool json_get_str(const char *json, const char *key, char *out, size_t out_sz)
{
    const char *val = value_of(json, key);
    return extract_string(val, out, out_sz);
}

bool json_get_int(const char *json, const char *key, int32_t *out)
{
    const char *val = value_of(json, key);
    if (!val) return false;
    if (*val == '-' || (*val >= '0' && *val <= '9')) {
        *out = (int32_t)strtol(val, NULL, 10);
        return true;
    }
    return false;
}

bool json_asset_url(const char *json, const char *asset_name, char *url, size_t url_sz)
{
    const char *p = json;

    while ((p = strstr(p, asset_name)) != NULL) {
        // Verify this occurrence is a JSON string value, not a substring
        if (p > json && *(p - 1) == '"') {
            const char *after = p + strlen(asset_name);
            if (*after == '"') {
                // Found "asset_name" as a string value.
                // Search forward in this asset block for browser_download_url.
                const char *dl = strstr(after, "browser_download_url");
                if (!dl) return false;
                dl = value_of(dl, "browser_download_url");
                if (!dl) return false;
                return extract_string(dl, url, url_sz);
            }
        }
        p++;
    }
    return false;
}
