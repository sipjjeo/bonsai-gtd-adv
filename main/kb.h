#pragma once
#include <cstddef>
#include <string>
#include <vector>

/* Obsidian-vault compatible Markdown knowledge base stored on the FAT partition
 * under KB_ROOT (default /data/kb).  Files keep their vault-relative paths
 * (nested folders allowed), only .md / .markdown / .txt are indexed.
 * A note can be disabled (excluded from AI context) via /data/kb_disabled.txt. */
struct KbDoc {
    std::string path;    /* vault-relative path, '/' separated, e.g. "装修/预算.md" */
    std::string title;   /* first H1 / first line / filename stem */
    std::string folder;  /* directory part, "" for root */
    int bytes = 0;
    long long mtime = 0;
    bool enabled = true;
};

#define KB_MAX_FILE   48000   /* per-note import limit (bytes, UTF-8) */
#define KB_MAX_TOTAL  1600000 /* total KB size limit (bytes) */
#define KB_MAX_EDIT   8000    /* max note size editable on-device */
#define KB_MAX_DOCS   300

void kb_set_root(const std::string &root);
const std::string &kb_root();

/* Normalise '\' to '/', strip leading "./" and '/'. */
std::string kb_norm_rel(const std::string &rel);
/* Valid: relative, no "..", no hidden segments, FAT-safe chars, allowed extension. */
bool kb_rel_ok(const std::string &rel);

std::vector<KbDoc> kb_list();                 /* recursive scan, sorted by title */
size_t kb_total_bytes();
int kb_enabled_count();
bool kb_is_enabled(const std::string &rel);

bool kb_read(const std::string &rel, std::string &out);
/* File size in bytes (0 for empty), or -1 if missing / invalid path. */
long kb_file_size(const std::string &rel);
/* Streaming, low-RAM reader for the note screen: converts a note to wrapped
 * display lines (max ~200px wide) with the same Markdown rules as md_plain().
 * Counts all display lines and appends lines [first, first+count) to *out.
 * Returns the total number of display lines. */
/* px: body font size in px (matches the GTD font setting); used for wrap width. */
int kb_stream_lines(const std::string &rel, int first, int count, std::vector<std::string> *out, int px = 11);
bool kb_write(const std::string &rel, const std::string &content, std::string *err = nullptr);
bool kb_delete(const std::string &rel);
bool kb_set_enabled(const std::string &rel, bool enabled);
/* Create "# title\n\n" note; returns rel path or "" on failure. */
std::string kb_new_note(const std::string &title);

/* ---- Markdown / Obsidian rendering ---- */
std::string md_title(const std::string &content, const std::string &fallback);
/* Obsidian markdown -> readable plain text (frontmatter removed, wikilinks
 * resolved to their display text, checkboxes -> □/■, tables flattened ...). */
std::string md_plain(const std::string &content);

/* ---- RAG ---- */
/* Retrieve chunks relevant to `query` from enabled notes and build a prompt
 * block (catalog + snippets + grounding rules) no larger than maxBytes.
 * Returns "" when the KB is empty.  *found tells whether any snippet matched,
 * *used_titles receives the distinct titles of the matched notes. */
std::string kb_build_context(const std::string &query, size_t maxBytes,
                             std::vector<std::string> *used_titles, bool *found);

/* ---- Knowledge graph (Obsidian [[wikilinks]] / ![[embeds]]) ---- */
struct KbEdge { int from = 0; int to = 0; };
#define KB_MAX_EDGES 600
/* Scan every note in `docs` for [[wikilinks]] / ![[embeds]], resolve each one to
 * a doc index (by path, path without extension, file stem or title; trailing
 * .md, |alias and #heading are ignored; self links and duplicates dropped,
 * attachment embeds like ![[img.png]] skipped).  Writes the edges, the
 * in+out degree per doc and the number of unresolved links.  Returns edges. */
int kb_graph_build(const std::vector<KbDoc> &docs, std::vector<KbEdge> *edges,
                   std::vector<int> *degree, int *unresolved = nullptr);