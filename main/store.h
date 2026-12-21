#pragma once
#include <string>
#include <vector>
#include <utility>

struct Item {
    long long id = 0;
    long long parent = 0;
    int pos = 0;
    std::string title;
    std::string note;
    std::string type = "待办";   /* 项目 / 任务 / 待办 / 备注 */
    int status = 0;              /* 0 待办 1 进行中 2 等待中 3 已完成 */
    int progress = 0;            /* 0..100 */
    int prio = 0;                /* 0 无 1 A(高) 2 B(中) 3 C(低) */
    std::string category;
    std::string context;
    std::string start_date;
    std::string due;
    std::string created;
    std::string done_at;
    int folded = 0;
};

struct ViewDef {
    long long id = 0;
    std::string name;
    int kind = 0;
    int arg = 0;
    std::string filter;
    int builtin = 0;
};

struct ChatMsg {
    long long id = 0;
    std::string role; /* user / assistant */
    std::string content;
    long long ts = 0;
};

/* View kinds */
enum ViewKind { VK_ALL = 0, VK_OPEN = 1, VK_NEXT = 2, VK_WAIT = 3, VK_PROJ = 4, VK_DUEWEEK = 5, VK_CUSTOM = 6 };

bool view_matches(const ViewDef &v, const Item &it);

/* JSON-file backed store (flat file under /data, atomic tmp+rename). */
class Store {
public:
    std::string dir;
    std::vector<Item> items;
    std::vector<ViewDef> views;
    std::vector<ChatMsg> chat;
    std::vector<std::pair<std::string, std::string>> settings;
    bool dirty = false;
    std::string last_error;

    bool open(const std::string &dataDir);
    bool load();
    bool save();
    void markDirty() { dirty = true; }

    std::string getSetting(const std::string &k, const std::string &def = "") const;
    void setSetting(const std::string &k, const std::string &v);
    int getSettingInt(const std::string &k, int def) const;

    void ensureDefaults();
    Item *findItem(long long id);
    const Item *findItem(long long id) const;
    long long insertItem(Item it);
    void updateItem(const Item &it);
    void deleteItemRecursive(long long id);
    std::vector<long long> childIds(long long parent) const;
    void swapPos(long long a, long long b);
    long long inboxFolderId();
    bool isAncestor(long long ancestor, long long id) const;

    long long insertView(const ViewDef &v);
    void deleteView(long long id);

    std::vector<ChatMsg> loadChat(int limit) const;
    void addChat(const std::string &role, const std::string &content);
    void clearChat();

    std::string gtdSummary() const;
};