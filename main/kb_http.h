#pragma once
#include <string>

/* Tiny HTTP server used only while the "导入知识库" screen is open on Wi-Fi:
 *   GET  /          upload page (pick an Obsidian vault folder / .md files in a browser)
 *   POST /api/put?p=<urlencoded vault-relative path>   raw body = file content
 * Files land in kb_root(); hidden folders are skipped on the client side. */
bool kb_http_start(int port = 8080);
void kb_http_stop();
bool kb_http_running();
/* Number of files accepted on /api/put since kb_http_start() (thread-safe read). */
int kb_http_uploaded();
/* Basename of the most recently accepted file (thread-safe copy). */
std::string kb_http_last();