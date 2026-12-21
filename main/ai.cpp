#include "ai.h"
#include "json.h"
#include "util.h"
#include <cstring>
#include <ctime>
#include <mutex>
#include <sys/time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "nvs_flash.h"

static const char *TAG = "ai";

/* ------------------------------ Wi-Fi + SNTP ------------------------------ */
static bool s_net_inited = false;
static bool s_connected = false;
static bool s_connecting = false;
static bool s_sntp_started = false;
static std::string s_ssid, s_pass;
static std::string s_ip;
static int64_t s_last_try_ms = 0;

static void time_sync_cb(struct timeval *tv) {
    setenv("TZ", "CST-8", 1);
    tzset();
    ESP_LOGI(TAG, "SNTP synced: %lld", (long long)tv->tv_sec);
}

static void net_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (!s_ssid.empty()) esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_connected = false;
        s_connecting = false;
        s_ip.clear();
        s_last_try_ms = now_ms();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_connected = true;
        s_connecting = false;
        if (data) {
            const ip_event_got_ip_t *ev = (const ip_event_got_ip_t *)data;
            char ipb[20] = {0};
            esp_ip4addr_ntoa(&ev->ip_info.ip, ipb, sizeof ipb);
            s_ip = ipb;
        }
        ESP_LOGI(TAG, "got ip %s", s_ip.c_str());
        if (!s_sntp_started) {
            setenv("TZ", "CST-8", 1);
            tzset();
            esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
            cfg.sync_cb = time_sync_cb;
            esp_netif_sntp_init(&cfg);
            s_sntp_started = true;
        } else {
            esp_netif_sntp_start();
        }
    }
}

void ai_net_init(void) {
    if (s_net_inited) return;
    s_net_inited = true;
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    ESP_ERROR_CHECK(esp_netif_init());
    esp_err_t ee = esp_event_loop_create_default();
    (void)ee;
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wcfg));
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, net_event, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, net_event, NULL, NULL);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
}

void ai_net_set_creds(const std::string &ssid, const std::string &pass) {
    if (!s_net_inited) return;
    if (ssid == s_ssid && pass == s_pass) return;
    s_ssid = ssid;
    s_pass = pass;
    s_connected = false;
    s_connecting = false;
    s_ip.clear();
    esp_wifi_disconnect();
    if (ssid.empty()) return;
    wifi_config_t c;
    memset(&c, 0, sizeof c);
    size_t sl = ssid.size() > sizeof c.sta.ssid - 1 ? sizeof c.sta.ssid - 1 : ssid.size();
    size_t pl = pass.size() > sizeof c.sta.password - 1 ? sizeof c.sta.password - 1 : pass.size();
    memcpy(c.sta.ssid, ssid.data(), sl);
    memcpy(c.sta.password, pass.data(), pl);
    c.sta.threshold.authmode = pass.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA_PSK;
    esp_err_t e = esp_wifi_set_config(WIFI_IF_STA, &c);
    if (e != ESP_OK) { ESP_LOGE(TAG, "set_config failed %d", e); return; }
    s_connecting = true;
    s_last_try_ms = now_ms();
    esp_wifi_connect();
}

void ai_net_poll(void) {
    if (!s_net_inited || s_ssid.empty() || s_connected || s_connecting) return;
    if (now_ms() - s_last_try_ms > 8000) {
        s_connecting = true;
        s_last_try_ms = now_ms();
        esp_wifi_connect();
    }
}

bool ai_net_connected(void) { return s_connected; }
std::string ai_net_ssid(void) { return s_ssid; }
std::string ai_net_ip(void) { return s_ip; }
std::string ai_net_status_text(void) {
    if (s_connected) return "Wi-Fi ✓";
    if (s_connecting) return "Wi-Fi …";
    if (!s_ssid.empty()) return "Wi-Fi ×";
    return "Wi-Fi -";
}

/* ------------------------------ Streaming AI ------------------------------ */
static TaskHandle_t s_task = NULL;
static volatile int s_state = AI_IDLE;
static volatile bool s_cancel = false;
static std::mutex s_mtx;
static std::string s_pending;   /* tokens not yet consumed by UI */
static std::string s_full;      /* full assistant text */
static std::string s_err;

static const char *SYSTEM_SUFFIX = "\n\n你是 Bonsai GTD 助手，运行在 240x135 的掌上设备上。回答简洁、分点、短句，中文为主，总字数尽量不超过 180 字。";

struct SseCtx {
    std::string line;
    std::string raw;
    bool saw_sse = false;
    bool got_content = false;
};

static void push_delta(const std::string &t) {
    if (t.empty()) return;
    std::lock_guard<std::mutex> lk(s_mtx);
    s_pending += t;
    s_full += t;
}

static void process_sse_line(SseCtx *ctx, std::string line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    if (line.empty()) return;
    if (starts_with(line, "data:")) {
        ctx->saw_sse = true;
        std::string payload = trim(line.substr(5));
        if (payload == "[DONE]") return;
        bool ok = false;
        Json j = Json::parse(payload, &ok);
        if (!ok) return;
        if (const Json *err = j.get("error")) {
            std::string msg = err->as_str("");
            if (msg.empty()) { if (const Json *m = err->get("message")) msg = m->as_str(""); }
            std::lock_guard<std::mutex> lk(s_mtx);
            s_err = msg.empty() ? "API error" : msg;
            return;
        }
        const Json *ch = j.get("choices");
        if (!ch || ch->type != Json::ARR || ch->arr.empty()) return;
        const Json *c0 = &ch->arr[0];
        const Json *delta = c0->get("delta");
        std::string piece;
        if (delta) piece = delta->as_str("");
        if (piece.empty() && delta) {
            if (const Json *ct = delta->get("content")) piece = ct->as_str("");
        }
        if (piece.empty()) {
            const Json *msg = c0->get("message");
            if (msg) piece = msg->as_str("");
        }
        if (!piece.empty()) { ctx->got_content = true; push_delta(piece); }
    } else if (line[0] == ':' || starts_with(line, "event:") || starts_with(line, "id:") || starts_with(line, "retry:")) {
        /* SSE comment/field, ignore */
    } else {
        ctx->raw += line;
        ctx->raw += "\n";
    }
}

static esp_err_t http_event(esp_http_client_event_t *evt) {
    SseCtx *ctx = (SseCtx *)evt->user_data;
    if (evt->event_id == HTTP_EVENT_ON_DATA) {
        if (evt->data_len > 0 && ctx) {
            const char *p = (const char *)evt->data;
            for (int i = 0; i < evt->data_len; i++) {
                char c = p[i];
                if (c == '\n') {
                    process_sse_line(ctx, ctx->line);
                    ctx->line.clear();
                    if (ctx->raw.size() > 32768) ctx->raw.erase(0, 8192);
                } else if (ctx->line.size() < 4096 && c != '\r') {
                    ctx->line.push_back(c);
                }
            }
        }
    } else if (evt->event_id == HTTP_EVENT_ON_FINISH) {
        if (ctx && !ctx->line.empty()) { process_sse_line(ctx, ctx->line); ctx->line.clear(); }
    }
    if (s_cancel) return ESP_FAIL;
    return ESP_OK;
}

struct AiJob {
    AiConfig cfg;
    std::string body;
};

static AiJob *s_job = NULL;

static void ai_worker(void *arg) {
    (void)arg;
    AiJob *job = s_job;
    std::string base = trim(job->cfg.base_url);
    while (!base.empty() && base.back() == '/') base.pop_back();
    std::string url = base + "/chat/completions";
    std::string key = job->cfg.api_key;

    esp_http_client_config_t hc = {};
    hc.url = url.c_str();
    hc.method = HTTP_METHOD_POST;
    hc.timeout_ms = 60000;
    hc.buffer_size = 1024;
    hc.buffer_size_tx = 1024;
    hc.crt_bundle_attach = esp_crt_bundle_attach;
    hc.event_handler = http_event;
    SseCtx ctx;
    hc.user_data = &ctx;

    esp_http_client_handle_t client = esp_http_client_init(&hc);
    if (!client) {
        std::lock_guard<std::mutex> lk(s_mtx);
        s_err = "http init failed";
        s_state = AI_ERROR;
        delete job; s_job = NULL;
        vTaskDelete(NULL);
        return;
    }
    esp_http_client_set_method(client, HTTP_METHOD_POST);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Accept", "text/event-stream");
    std::string auth = "Bearer " + key;
    if (!key.empty()) esp_http_client_set_header(client, "Authorization", auth.c_str());
    esp_http_client_set_post_field(client, job->body.c_str(), (int)job->body.size());

    esp_err_t err = esp_http_client_perform(client);
    /* flush trailing line */
    if (!ctx.line.empty()) { process_sse_line(&ctx, ctx.line); ctx.line.clear(); }
    int status = esp_http_client_get_status_code(client);
    if (s_cancel) {
        std::lock_guard<std::mutex> lk(s_mtx);
        s_err = "已取消";
        s_state = AI_ERROR;
    } else if (err != ESP_OK) {
        std::lock_guard<std::mutex> lk(s_mtx);
        if (s_err.empty()) s_err = std::string("网络错误: ") + esp_err_to_name(err);
        s_state = AI_ERROR;
    } else if (status < 200 || status >= 300) {
        std::lock_guard<std::mutex> lk(s_mtx);
        if (s_err.empty()) s_err = "HTTP " + std::to_string(status) + ": " + ctx.raw.substr(0, 160);
        s_state = AI_ERROR;
    } else {
        /* Non-stream JSON response fallback */
        if (!ctx.saw_sse) {
            std::string raw = ctx.raw + ctx.line;
            bool ok = false;
            Json j = Json::parse(raw, &ok);
            std::string piece;
            if (ok && j.type == Json::OBJ) {
                if (const Json *e = j.get("error")) {
                    piece = "";
                    const Json *mm = e->get("message");
                    std::lock_guard<std::mutex> lk(s_mtx);
                    s_err = mm ? mm->as_str("API error") : "API error";
                }
                if (const Json *ch = j.get("choices"); ch && ch->type == Json::ARR && !ch->arr.empty()) {
                    const Json *msg = ch->arr[0].get("message");
                    if (msg) piece = msg->as_str("");
                }
            }
            if (!piece.empty()) push_delta(piece);
        }
        std::lock_guard<std::mutex> lk(s_mtx);
        if (!s_err.empty()) s_state = AI_ERROR;
        else if (s_full.empty()) { s_err = "空响应"; s_state = AI_ERROR; }
        else s_state = AI_DONE;
    }
    esp_http_client_cleanup(client);
    delete job;
    s_job = NULL;
    s_task = NULL;
    vTaskDelete(NULL);
}

bool ai_chat_start(const AiConfig &cfg, const std::string &system_prompt,
                   const std::vector<std::pair<std::string, std::string>> &messages) {
    if (s_state == AI_BUSY) return false;
    if (cfg.base_url.empty() || cfg.model.empty()) {
        std::lock_guard<std::mutex> lk(s_mtx);
        s_err = "未配置 AI：请在 设置 → AI API Key 填写地址/模型/Key";
        s_state = AI_ERROR;
        return false;
    }
    AiJob *job = new AiJob();
    job->cfg = cfg;
    Json body = Json::make_obj();
    body.set("model", Json::make_str(cfg.model));
    body.set("stream", Json::make_bool(true));
    body.set("max_tokens", Json::make_num(512));
    Json msgs = Json::make_arr();
    {
        Json sm = Json::make_obj();
        sm.set("role", Json::make_str("system"));
        sm.set("content", Json::make_str(system_prompt + SYSTEM_SUFFIX));
        msgs.push(sm);
    }
    for (auto &m : messages) {
        Json mj = Json::make_obj();
        mj.set("role", Json::make_str(m.first));
        mj.set("content", Json::make_str(m.second));
        msgs.push(mj);
    }
    body.set("messages", msgs);
    job->body = body.dump();
    {
        std::lock_guard<std::mutex> lk(s_mtx);
        s_pending.clear();
        s_full.clear();
        s_err.clear();
    }
    s_cancel = false;
    s_job = job;
    s_state = AI_BUSY;
    /* Stack: TLS handshake + JSON parse need headroom on ESP32-S3 */
    if (xTaskCreate(ai_worker, "ai_worker", 14336, NULL, 5, &s_task) != pdPASS) {
        delete job; s_job = NULL;
        std::lock_guard<std::mutex> lk(s_mtx);
        s_err = "内存不足";
        s_state = AI_ERROR;
        return false;
    }
    return true;
}

void ai_cancel(void) {
    if (s_state == AI_BUSY) s_cancel = true;
}

int ai_state(void) { return s_state; }

bool ai_take_delta(std::string &out) {
    std::lock_guard<std::mutex> lk(s_mtx);
    if (s_pending.empty()) return false;
    out += s_pending;
    s_pending.clear();
    return true;
}

std::string ai_error(void) {
    std::lock_guard<std::mutex> lk(s_mtx);
    return s_err;
}

std::string ai_full_text(void) {
    std::lock_guard<std::mutex> lk(s_mtx);
    return s_full;
}