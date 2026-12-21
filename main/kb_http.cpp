#include "kb_http.h"
#include "kb.h"
#include "util.h"
#include <cstdio>
#include <cstring>
#include <mutex>

#include "esp_log.h"
#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "kb_http";

static httpd_handle_t s_srv = NULL;
static int s_port = 8080;
static volatile int s_uploads = 0;
static std::mutex s_mtx;
static std::string s_last = "none";

static const char kPage[] = R"HTML(<!doctype html><html lang="zh"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Bonsai GTD · 知识库导入</title>
<style>body{font-family:system-ui,-apple-system,"Segoe UI",sans-serif;margin:0;background:#f6f4ef;color:#222}main{max-width:680px;margin:0 auto;padding:22px}h1{font-size:21px;margin:0 0 6px}button{font-size:15px;padding:10px 16px;border-radius:8px;border:0;background:#3f7b6b;color:#fff;cursor:pointer;margin:4px 8px 4px 0}button:disabled{opacity:.5}.card{background:#fff;border:1px solid #e2ddd2;border-radius:12px;padding:14px 18px;margin-top:14px}#log{margin-top:14px;font-size:13px;max-height:300px;overflow:auto;background:#fff;border:1px solid #e2ddd2;border-radius:8px;padding:10px;white-space:pre-wrap}.ok{color:#2a7a4b}.err{color:#b33}.muted{font-size:13px;color:#666}code{background:#eee;padding:1px 4px;border-radius:4px}</style></head><body><main>
<h1>🌱 Bonsai GTD · Obsidian 知识库导入</h1>
<p class="muted">把整个 Obsidian 库或单个笔记上传到 Cardputer（ADV / v1.1 通用）。只上传 <b>.md / .markdown / .txt</b>（≤48KB），自动跳过 <code>.obsidian</code>、<code>.trash</code> 等隐藏目录和图片附件。同名笔记会覆盖设备上的旧版本。</p>
<div class="card"><p><b>方式一：选择整个 Obsidian 库文件夹（推荐）</b></p>
<input id="dir" type="file" webkitdirectory multiple style="display:none"><button id="b1" onclick="dir.click()">选择库文件夹</button>
<p><b>方式二：选择若干 .md 文件</b></p>
<input id="files" type="file" accept=".md,.markdown,.txt,text/markdown" multiple style="display:none"><button id="b2" onclick="files.click()">选择笔记文件</button></div>
<div id="log">等待选择…</div>
<p class="muted">上传完成后在设备上按 ` 返回知识库列表即可看到新笔记；AI 问答会自动检索已启用的笔记，并在回答中标注来源。</p>
</main><script>
const log=document.getElementById('log');let busy=false;
function say(t,cls){const d=document.createElement('div');if(cls)d.className=cls;d.textContent=t;log.appendChild(d);log.scrollTop=log.scrollHeight;}
async function upload(list){
 if(busy)return;
 const all=[...list];
 const files=all.filter(f=>/\.(md|markdown|txt)$/i.test(f.name)&&f.size>0&&f.size<=48000&&!f.webkitRelativePath.split('/').some(s=>s.startsWith('.')));
 if(!files.length){log.innerHTML='';say('没有可上传的 .md/.markdown/.txt 文件（或超过 48KB）','err');return;}
 busy=true;document.getElementById('b1').disabled=true;document.getElementById('b2').disabled=true;log.innerHTML='';
 say('准备上传 '+files.length+' 篇（共 '+all.length+' 个文件）…');let ok=0,fail=0;
 for(let i=0;i<files.length;i++){
  const f=files[i];let p=f.webkitRelativePath||f.name;const i0=p.indexOf('/');if(i0>0)p=p.slice(i0+1);
  try{const r=await fetch('/api/put?p='+encodeURIComponent(p),{method:'POST',body:f});const t=await r.text();
   if(r.ok&&t.startsWith('OK')){ok++;say('✓ '+p,'ok');}else{fail++;say('✗ '+p+' → '+t,'err');}}
  catch(e){fail++;say('✗ '+p+' → 网络错误','err');}
  document.title='上传中 '+(i+1)+'/'+files.length+' 成功'+ok+' 失败'+fail;
 }
 say('完成：成功 '+ok+' 篇，失败 '+fail+' 篇','ok');document.title='Bonsai GTD 知识库导入';
 busy=false;document.getElementById('b1').disabled=false;document.getElementById('b2').disabled=false;
}
dir.onchange=e=>upload(e.target.files);files.onchange=e=>upload(e.target.files);
</script></body></html>)HTML";

static std::string url_decode(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        if (c == '+') { out += ' '; continue; }
        if (c == '%' && i + 2 < s.size()) {
            auto hv = [](char h) -> int {
                if (h >= '0' && h <= '9') return h - '0';
                if (h >= 'a' && h <= 'f') return h - 'a' + 10;
                if (h >= 'A' && h <= 'F') return h - 'A' + 10;
                return -1;
            };
            int a = hv(s[i + 1]), b = hv(s[i + 2]);
            if (a >= 0 && b >= 0) { out += (char)((a << 4) | b); i += 2; continue; }
        }
        out += c;
    }
    return out;
}

static esp_err_t root_get(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, kPage, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t put_post(httpd_req_t *req) {
    char qbuf[220];
    std::string rel;
    if (httpd_req_get_url_query_str(req, qbuf, sizeof qbuf) == ESP_OK) {
        char val[180];
        if (httpd_query_key_value(qbuf, "p", val, sizeof val) == ESP_OK) rel = kb_norm_rel(url_decode(val));
    }
    if (!kb_rel_ok(rel)) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_send(req, "非法文件名（仅支持 .md/.markdown/.txt，禁止 .. 与隐藏目录）", HTTPD_RESP_USE_STRLEN);
    }
    int total = (int)req->content_len;
    if (total <= 0 || total > KB_MAX_FILE) {
        httpd_resp_set_status(req, "413 Payload Too Large");
        return httpd_resp_send(req, "文件为空或超过 48KB 限制", HTTPD_RESP_USE_STRLEN);
    }
    std::string full = kb_root() + "/" + rel;
    size_t oldsz = 0;
    {
        FILE *of = fopen(full.c_str(), "rb");
        if (of) { fseek(of, 0, SEEK_END); oldsz = (size_t)ftell(of); fclose(of); }
    }
    if (kb_total_bytes() - oldsz + (size_t)total > KB_MAX_TOTAL) {
        httpd_resp_set_status(req, "507 Insufficient Storage");
        return httpd_resp_send(req, "知识库空间已满", HTTPD_RESP_USE_STRLEN);
    }
    size_t slash = full.rfind('/');
    if (slash != std::string::npos) mkdir_p(full.substr(0, slash));
    std::string tmp = full + ".kbtmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_send(req, "无法写入存储", HTTPD_RESP_USE_STRLEN);
    }
    static char buf[1460];
    int got = 0, timeouts = 0;
    while (got < total) {
        int r = httpd_req_recv(req, buf, std::min<int>(sizeof buf, total - got));
        if (r == HTTPD_SOCK_ERR_TIMEOUT) { if (++timeouts > 6) break; continue; }
        if (r <= 0) break;
        if ((int)fwrite(buf, 1, r, f) != r) break;
        got += r;
    }
    fclose(f);
    if (got != total) {
        remove(tmp.c_str());
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_send(req, "上传中断", HTTPD_RESP_USE_STRLEN);
    }
    remove(full.c_str());
    if (rename(tmp.c_str(), full.c_str()) != 0) {
        remove(tmp.c_str());
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_send(req, "保存失败", HTTPD_RESP_USE_STRLEN);
    }
    {
        std::lock_guard<std::mutex> lk(s_mtx);
        s_uploads = s_uploads + 1;
        const char *bn = strrchr(rel.c_str(), '/');
        s_last = bn ? bn + 1 : rel;
    }
    ESP_LOGI(TAG, "uploaded %s (%d bytes)", rel.c_str(), total);
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    std::string okmsg = "OK " + rel + "\n";
    return httpd_resp_send(req, okmsg.c_str(), okmsg.size());
}

bool kb_http_start(int port) {
    if (s_srv) return true;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = port;
    /* handler scans the KB (fopen/fread, std::string, VFS) on this task's stack: 8KB overflowed */
    cfg.stack_size = 10240;
    cfg.max_uri_handlers = 6;
    /* LWIP_MAX_SOCKETS=8 leaves at most 5 sockets for httpd; the IDF default (7) is rejected */
    cfg.max_open_sockets = 4;
    cfg.lru_purge_enable = true;
    cfg.keep_alive_enable = false;
    cfg.recv_wait_timeout = 10;
    cfg.send_wait_timeout = 10;
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    esp_err_t e = httpd_start(&s_srv, &cfg);
    if (e != ESP_OK) {
        ESP_LOGW(TAG, "httpd_start failed: %s", esp_err_to_name(e));
        s_srv = NULL;
        return false;
    }
    httpd_uri_t u_root = {};
    u_root.uri = "/";
    u_root.method = HTTP_GET;
    u_root.handler = root_get;
    httpd_register_uri_handler(s_srv, &u_root);
    httpd_uri_t u_put = {};
    u_put.uri = "/api/put";
    u_put.method = HTTP_POST;
    u_put.handler = put_post;
    httpd_register_uri_handler(s_srv, &u_put);
    {
        std::lock_guard<std::mutex> lk(s_mtx);
        s_uploads = 0;
        s_last = "none";
    }
    s_port = port;
    ESP_LOGI(TAG, "HTTP import server on port %d", port);
    return true;
}

void kb_http_stop() {
    if (!s_srv) return;
    httpd_stop(s_srv);
    s_srv = NULL;
    ESP_LOGI(TAG, "HTTP import server stopped");
}
bool kb_http_running() { return s_srv != NULL; }
int kb_http_uploaded() { return s_uploads; }
std::string kb_http_last() {
    std::lock_guard<std::mutex> lk(s_mtx);
    return s_last;
}