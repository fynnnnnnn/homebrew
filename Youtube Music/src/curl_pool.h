// SPDX-License-Identifier: GPL-3.0-or-later
// Reused curl handles. A handle keeps its connections, so the next request to the same server skips the TCP and TLS
// handshake and the parsing of the certificate list, which are the slow part on the console.
#pragma once
#include <curl/curl.h>
CURL *curl_take();
void curl_give(CURL *handle);
