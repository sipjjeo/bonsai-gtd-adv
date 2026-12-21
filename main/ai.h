#pragma once
#include <string>
#include <vector>

/* Networking (Wi-Fi STA 2.4G + SNTP) and OpenAI-compatible streaming LLM client. */

struct AiConfig {
    std::string base_url;
    std::string model;
    std::string api_key;
};

void ai_net_init(void);
/* Update creds and (re)connect if changed. Empty ssid => stay offline. */
void ai_net_set_creds(const std::string &ssid, const std::string &pass);
void ai_net_poll(void);
bool ai_net_connected(void);
std::string ai_net_ssid(void);
/* "Wi-Fi ✓" / "Wi-Fi …" / "Wi-Fi -" for the top bar */
std::string ai_net_status_text(void);
/* Dotted IPv4 of the STA interface, or "" when not connected. */
std::string ai_net_ip(void);

enum AiState { AI_IDLE = 0, AI_BUSY = 1, AI_DONE = 2, AI_ERROR = 3 };

/* Start a streaming chat request in a background task. history = user/assistant pairs (without system). */
bool ai_chat_start(const AiConfig &cfg, const std::string &system_prompt,
                   const std::vector<std::pair<std::string, std::string>> &messages);
void ai_cancel(void);
int ai_state(void);
/* Move newly received tokens into out; returns true if any were appended. */
bool ai_take_delta(std::string &out);
std::string ai_error(void);
std::string ai_strip_think(const std::string &in);
/* Full assistant text accumulated so far for the current/last request. */
std::string ai_full_text(void);