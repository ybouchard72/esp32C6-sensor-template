#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Minimal JSON value extractor — enough for flat config objects and GitHub API.
// Not a full parser: no nesting, no array iteration, no unicode escapes.

// Extract a string value for 'key'. Returns true on success.
bool json_get_str(const char *json, const char *key, char *out, size_t out_sz);

// Extract an integer value for 'key'. Returns true on success.
bool json_get_int(const char *json, const char *key, int32_t *out);

// Find the first asset in a GitHub releases JSON where "name" == asset_name,
// then extract its "browser_download_url". Returns true on success.
bool json_asset_url(const char *json, const char *asset_name, char *url, size_t url_sz);
