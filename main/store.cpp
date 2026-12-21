#include "store.h"
#include "json.h"
#include "util.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>

bool view_matches(const ViewDef &v, const Item &it) {
    if (v.kind == VK_ALL) return true;
    if (v.kind == VK_OPEN) return it.status != 3;
    if (v.kind == VK_NEXT) return it.status != 3 && it.type == "待办";
    if (v.kind == VK_WAIT) return it.status == 2;
    if (v.kind == VK_PROJ) return it.type == "项目" && it.status != 3;
    if (v.kind == VK_DUEWEEK) {
        if (it.status == 3 || it.due.empty()) return false;
        int d = ymd_diff_from_today(it.due);
        return d >= 0 && d <= 7;
    }
    if (v.kind == VK_CUSTOM) {
        for (auto &raw : split(v.filter, ';')) {
            std::string rule = trim(raw);
            if (rule.empty()) continue;
            size_t op = rule.find("<="), op2 = rule.find(">=");
            if (op != std::string::npos) {
                std::string lhs = trim(rule.substr(0, op)), rhs = trim(rule.substr(op + 2));
                if (lhs == "due") { if (it.due.empty() || ymd_diff_from_today(it.due) > atoi(rhs.c_str())) return false; }
                else if (lhs == "prio") { if (it.prio == 0 || it.prio > atoi(rhs.c_str())) return false; }
                else if (lhs == "progress") { if (it.progress > atoi(rhs.c_str())) return false; }
                continue;
            }
            if (op2 != std::string::npos) {
                std::string lhs = trim(rule.substr(0, op2)), rhs = trim(rule.substr(op2 + 2));
                if (lhs == "due") { if (it.due.empty() || ymd_diff_from_today(it.due) < atoi(rhs.c_str())) return false; }
                else if (lhs == "prio") { if (it.prio < atoi(rhs.c_str())) return false; }
                else if (lhs == "progress") { if (it.progress < atoi(rhs.c_str())) return false; }
                continue;
            }
            size_t eq = rule.find('=');
            if (eq == std::string::npos) continue;
            std::string lhs = trim(rule.substr(0, eq)), rhs = trim(rule.substr(eq + 1));
            if (lhs == "type") { if (it.type != rhs) return false; }
            else if (lhs == "status") { if (it.status != atoi(rhs.c_str())) return false; }
            else if (lhs == "prio") { if (it.prio != atoi(rhs.c_str())) return false; }
            else if (lhs == "tag") { if (it.context.find(rhs) == std::string::npos) return false; }
            else if (lhs == "cat") { if (it.category.find(rhs) == std::string::npos) return false; }
            else if (lhs == "due") {
                if (rhs == "today") { if (it.due != today_ymd()) return false; }
                else if (rhs == "week") { int d = ymd_diff_from_today(it.due); if (it.due.empty() || d < 0 || d > 7) return false; }
                else if (rhs == "overdue") { if (it.due.empty() || it.status == 3 || ymd_diff_from_today(it.due) >= 0) return false; }
                else if (it.due != rhs) return false;
            }
        }
        return true;
    }
    return true;
}

static std::string jstr(const Json *o, const char *k, const std::string &def = "") {
    if (!o) return def;
    const Json *v = o->get(k);
    return v && v->type == Json::STR ? v->s : def;
}
static long long jint(const Json *o, const char *k, long long def = 0) {
    if (!o) return def;
    const Json *v = o->get(k);
    return v && v->type == Json::NUM ? (long long)v->n : def;
}

bool Store::open(const std::string &dataDir) {
    dir = dataDir;
    mkdir_p(dir);
    bool ok = load();
    ensureDefaults();
    if (dirty) save();
    return ok;
}

bool Store::load() {
    bool ok = false;
    std::string raw = read_file(dir + "/bonsai.json", &ok);
    if (!ok) return false;
    bool parsed = false;
    Json root = Json::parse(raw, &parsed);
    if (!parsed || root.type != Json::OBJ) { last_error = "bad json"; return false; }

    items.clear();
    if (const Json *a = root.get("items"); a && a->type == Json::ARR) {
        for (auto &e : a->arr) {
            Item it;
            it.id = jint(&e, "id"); it.parent = jint(&e, "parent"); it.pos = (int)jint(&e, "pos");
            it.title = jstr(&e, "title"); it.note = jstr(&e, "note");
            it.type = jstr(&e, "type", "待办"); it.status = (int)jint(&e, "status");
            it.progress = (int)jint(&e, "progress"); it.prio = (int)jint(&e, "prio");
            it.category = jstr(&e, "category"); it.context = jstr(&e, "context");
            it.start_date = jstr(&e, "start_date"); it.due = jstr(&e, "due");
            it.created = jstr(&e, "created"); it.done_at = jstr(&e, "done_at");
            it.folded = (int)jint(&e, "folded");
            items.push_back(it);
        }
    }
    views.clear();
    if (const Json *a = root.get("views"); a && a->type == Json::ARR) {
        for (auto &e : a->arr) {
            ViewDef v;
            v.id = jint(&e, "id"); v.name = jstr(&e, "name"); v.kind = (int)jint(&e, "kind");
            v.arg = (int)jint(&e, "arg"); v.filter = jstr(&e, "filter"); v.builtin = (int)jint(&e, "builtin");
            views.push_back(v);
        }
    }
    settings.clear();
    if (const Json *o = root.get("settings"); o && o->type == Json::OBJ) {
        for (auto &p : o->obj) settings.push_back({p.first, p.second.as_str()});
    }
    chat.clear();
    if (const Json *a = root.get("chat"); a && a->type == Json::ARR) {
        for (auto &e : a->arr) {
            ChatMsg m;
            m.id = jint(&e, "id"); m.role = jstr(&e, "role"); m.content = jstr(&e, "content"); m.ts = jint(&e, "ts");
            chat.push_back(m);
        }
    }
    return true;
}

bool Store::save() {
    Json root = Json::make_obj();
    Json a = Json::make_arr();
    for (auto &it : items) {
        Json e = Json::make_obj();
        e.set("id", Json::make_num((double)it.id)); e.set("parent", Json::make_num((double)it.parent));
        e.set("pos", Json::make_num(it.pos)); e.set("title", Json::make_str(it.title)); e.set("note", Json::make_str(it.note));
        e.set("type", Json::make_str(it.type)); e.set("status", Json::make_num(it.status));
        e.set("progress", Json::make_num(it.progress)); e.set("prio", Json::make_num(it.prio));
        e.set("category", Json::make_str(it.category)); e.set("context", Json::make_str(it.context));
        e.set("start_date", Json::make_str(it.start_date)); e.set("due", Json::make_str(it.due));
        e.set("created", Json::make_str(it.created)); e.set("done_at", Json::make_str(it.done_at));
        e.set("folded", Json::make_num(it.folded));
        a.push(e);
    }
    root.set("items", a);
    a = Json::make_arr();
    for (auto &v : views) {
        Json e = Json::make_obj();
        e.set("id", Json::make_num((double)v.id)); e.set("name", Json::make_str(v.name));
        e.set("kind", Json::make_num(v.kind)); e.set("arg", Json::make_num(v.arg));
        e.set("filter", Json::make_str(v.filter)); e.set("builtin", Json::make_num(v.builtin));
        a.push(e);
    }
    root.set("views", a);
    Json s = Json::make_obj();
    for (auto &kv : settings) s.set(kv.first, Json::make_str(kv.second));
    root.set("settings", s);
    a = Json::make_arr();
    for (auto &m : chat) {
        Json e = Json::make_obj();
        e.set("id", Json::make_num((double)m.id)); e.set("role", Json::make_str(m.role));
        e.set("content", Json::make_str(m.content)); e.set("ts", Json::make_num((double)m.ts));
        a.push(e);
    }
    root.set("chat", a);

    std::string data = root.dump();
    std::string tmp = dir + "/bonsai.tmp";
    std::string dst = dir + "/bonsai.json";
    if (!write_file(tmp, data)) { last_error = "write tmp failed"; return false; }
    remove(dst.c_str());
    if (rename(tmp.c_str(), dst.c_str()) != 0) {
        /* some VFS versions can't rename over existing; try again after remove */
        std::string old = read_file(dst, nullptr);
        if (!write_file(dst, data)) { last_error = "write failed"; return false; }
    }
    dirty = false;
    return true;
}

std::string Store::getSetting(const std::string &k, const std::string &def) const {
    for (auto &p : settings) if (p.first == k) return p.second;
    return def;
}
void Store::setSetting(const std::string &k, const std::string &v) {
    for (auto &p : settings) if (p.first == k) { if (p.second != v) { p.second = v; dirty = true; } return; }
    settings.push_back({k, v});
    dirty = true;
}
int Store::getSettingInt(const std::string &k, int def) const {
    std::string v = getSetting(k, "");
    if (v.empty()) return def;
    return atoi(v.c_str());
}

void Store::ensureDefaults() {
    if (items.empty()) {
        Item folder;
        folder.title = "收集箱";
        folder.type = "备注";
        folder.parent = 0;
        folder.pos = 0;
        long long inboxId = insertItem(folder);

        std::string today = today_ymd();
        Item proj;
        proj.title = "装修厨房";
        proj.type = "项目";
        proj.status = 1;
        proj.progress = 45;
        proj.prio = 1;
        proj.category = "家";
        proj.parent = 0;
        proj.pos = 1;
        proj.note = "整体翻新：橱柜、台面、地面。预算控制在 8 万以内。";
        long long projId = insertItem(proj);

        auto K = [&](const char *title, const char *type, int status, int progress, int prio, const char *ctx, int dueIn, const char *note, long long parent, int pos, int folded = 0) {
            Item it;
            it.title = title; it.type = type; it.status = status; it.progress = progress; it.prio = prio;
            it.context = ctx; it.parent = parent; it.folded = folded; it.pos = pos;
            it.due = dueIn == 99 ? "" : ymd_add_days(today, dueIn);
            it.note = note;
            it.created = today;
            if (status == 3) it.done_at = ymd_add_days(today, -30);
            return insertItem(it);
        };
        K("量橱柜尺寸", "待办", 3, 0, 0, "", 2, "已完成：宽 3.2m × 高 2.4m，水槽在左。", projId, 0);
        K("联系木工老陈报价", "待办", 0, 0, 0, "@电话", 2, "问清：拆旧、水电改造、防水是否含在报价里；周末能否开工。", projId, 1);
        long long taskId = K("选定台面材料", "任务", 1, 40, 2, "", 99, "石英石 vs 岩板，预算 6000 以内。", projId, 2);
        K("去建材市场看石材", "待办", 0, 0, 0, "@外出", 6, "", taskId, 0);
        long long floorId = K("换客厅地板", "任务", 1, 10, 3, "", 99, "", projId, 3, 1);
        K("预约地板师傅", "待办", 0, 0, 0, "@电话", 8, "", floorId, 0);
        K("等物业回复装修许可", "待办", 2, 0, 0, "@物业", 4, "已提交申请表，等物业盖章。", projId, 4);
        (void)inboxId;
        dirty = true;
    }
    if (views.empty()) {
        ViewDef v1; v1.name = "全部"; v1.kind = VK_ALL; v1.builtin = 1; insertView(v1);
        v1 = ViewDef(); v1.name = "未完成"; v1.kind = VK_OPEN; v1.builtin = 1; insertView(v1);
        v1 = ViewDef(); v1.name = "下一步"; v1.kind = VK_NEXT; v1.builtin = 1; insertView(v1);
        v1 = ViewDef(); v1.name = "等待中"; v1.kind = VK_WAIT; v1.builtin = 1; insertView(v1);
        v1 = ViewDef(); v1.name = "项目"; v1.kind = VK_PROJ; v1.builtin = 1; insertView(v1);
        v1 = ViewDef(); v1.name = "本周到期"; v1.kind = VK_DUEWEEK; v1.builtin = 1; insertView(v1);
    }
}

Item *Store::findItem(long long id) {
    for (auto &it : items) if (it.id == id) return &it;
    return nullptr;
}
const Item *Store::findItem(long long id) const {
    for (auto &it : items) if (it.id == id) return &it;
    return nullptr;
}

long long Store::insertItem(Item it) {
    if (it.created.empty()) it.created = today_ymd();
    if (it.id == 0) {
        long long mx = 0;
        for (auto &x : items) if (x.id > mx) mx = x.id;
        it.id = mx + 1;
    }
    items.push_back(it);
    dirty = true;
    return it.id;
}

void Store::updateItem(const Item &it) {
    for (auto &x : items) if (x.id == it.id) { x = it; dirty = true; return; }
}

void Store::deleteItemRecursive(long long id) {
    std::vector<long long> stack{id};
    while (!stack.empty()) {
        long long cur = stack.back();
        stack.pop_back();
        for (auto c : childIds(cur)) stack.push_back(c);
        for (size_t i = 0; i < items.size(); i++) {
            if (items[i].id == cur) { items.erase(items.begin() + i); dirty = true; break; }
        }
    }
}

std::vector<long long> Store::childIds(long long parent) const {
    std::vector<std::pair<int, long long>> v;
    for (auto &it : items) if (it.parent == parent) v.push_back({it.pos, it.id});
    std::sort(v.begin(), v.end());
    std::vector<long long> out;
    for (auto &p : v) out.push_back(p.second);
    return out;
}

void Store::swapPos(long long a, long long b) {
    Item *ia = findItem(a), *ib = findItem(b);
    if (!ia || !ib) return;
    int t = ia->pos; ia->pos = ib->pos; ib->pos = t;
    dirty = true;
}

bool Store::isAncestor(long long ancestor, long long id) const {
    long long cur = id;
    int guard = 0;
    while (cur != 0 && guard++ < 64) {
        if (cur == ancestor) return true;
        const Item *it = findItem(cur);
        if (!it) break;
        cur = it->parent;
    }
    return false;
}

long long Store::inboxFolderId() {
    for (auto &it : items) if (it.parent == 0 && it.title == "收集箱") return it.id;
    Item folder; folder.title = "收集箱"; folder.type = "备注"; folder.parent = 0;
    int maxp = -1;
    for (auto &it : items) if (it.parent == 0) maxp = std::max(maxp, it.pos);
    folder.pos = maxp + 1;
    return insertItem(folder);
}

long long Store::insertView(const ViewDef &v) {
    ViewDef nv = v;
    if (nv.id == 0) {
        long long mx = 0;
        for (auto &x : views) if (x.id > mx) mx = x.id;
        nv.id = mx + 1;
    }
    views.push_back(nv);
    dirty = true;
    return nv.id;
}
void Store::deleteView(long long id) {
    for (size_t i = 0; i < views.size(); i++) if (views[i].id == id) { views.erase(views.begin() + i); dirty = true; break; }
}

std::vector<ChatMsg> Store::loadChat(int limit) const {
    std::vector<ChatMsg> out;
    int start = (int)chat.size() - limit;
    if (start < 0) start = 0;
    for (int i = start; i < (int)chat.size(); i++) out.push_back(chat[i]);
    return out;
}
void Store::addChat(const std::string &role, const std::string &content) {
    ChatMsg m;
    long long mx = 0;
    for (auto &x : chat) if (x.id > mx) mx = x.id;
    m.id = mx + 1;
    m.role = role;
    m.content = content;
    m.ts = now_unix();
    chat.push_back(m);
    while (chat.size() > 30) chat.erase(chat.begin());
    dirty = true;
}
void Store::clearChat() { chat.clear(); dirty = true; }

std::string Store::gtdSummary() const {
    std::string out;
    std::string today = today_ymd();
    out += "今天 " + today + "。以下是我的 GTD 大纲（缩进表示层级，[x] 已完成，[ ] 未完成）：\n";
    std::function<void(long long, int)> walk = [&](long long parent, int depth) {
        auto ids = childIds(parent);
        for (auto id : ids) {
            const Item *it = findItem(id);
            if (!it) continue;
            std::string line(depth * 2, ' ');
            line += (it->status == 3) ? "[x] " : "[ ] ";
            line += it->title;
            line += " <" + it->type;
            if (it->type == "项目" || it->type == "任务") line += " " + std::to_string(it->progress) + "%";
            if (it->prio > 0) line += " P" + std::to_string(it->prio);
            if (it->status == 1) line += " 进行中";
            if (it->status == 2) line += " 等待";
            if (it->status == 3) line += " 已完成";
            if (!it->category.empty()) line += " #" + it->category;
            if (!it->context.empty()) line += " " + it->context;
            if (!it->due.empty()) line += " 截止 " + it->due + "（" + std::to_string(ymd_diff_from_today(it->due)) + " 天后）";
            line += ">";
            out += line + "\n";
            if (!it->note.empty()) {
                std::string n = it->note;
                if (n.size() > 120) n = n.substr(0, 120) + "…";
                out += std::string(depth * 2 + 4, ' ') + "备注: " + n + "\n";
            }
            walk(id, depth + 1);
        }
    };
    walk(0, 0);
    return out;
}