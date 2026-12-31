#pragma once

/*
 * app/note_agent_adv.h — Progressive HELP, Synthetic Input, Diff Checkpoints,
 * Numbered Line Reads & Atomic Multi-Span PATCH (Pure C11).
 *
 * Included by app/note_agent.h after app/note_agent_ext.h.
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NOTE_DIFF_RING_CAP    = 8,
    NOTE_DIFF_MAX_BYTES   = 2 * 1024 * 1024,
    NOTE_DIFF_LCS_CELLS   = 65536,
    NOTE_DIFF_WIN_RAD     = 64,
    NOTE_DIFF_OUT_CAP     = 512 * 1024,
    NOTE_DIFF_LINE_INIT   = 64,
    NOTE_DIFF_GROW        = 2,
    NOTE_PATCH_MAX_SPANS  = 256,
    NOTE_PATCH_INIT_CAP   = 16,
    NOTE_LINES_OUT_CAP    = 1024 * 1024,
    NOTE_LINES_PAD        = 32,
};

typedef struct {
    u64   gen;
    u8   *data;
    isize len;
    i64   lines;
} NoteDiffSnap;

typedef struct {
    void        (*destroy)(void *self);
    i32           count;
    i32           head;
    NoteDiffSnap  snaps[NOTE_DIFF_RING_CAP];
} NoteDiffRing;

typedef struct {
    i64   off0;
    i64   off1;
    u8   *text;
    isize len;
} AgentPatchSpan;

struct AgentPatchBuf {
    b32             active;
    b32             failed;
    i32             tab_idx;
    u64             start_gen;
    AgentPatchSpan *spans;
    i32             count;
    i32             cap;
};

static void agent_patch_free(AgentPatchBuf *p) {
    if (!p) return;
    if (p->spans) {
        for (i32 i = 0; i < p->count; ++i) {
            if (p->spans[i].text) os_mem_free(p->spans[i].text);
        }
        os_mem_free(p->spans);
    }
    mem_zero(p, sizeof(*p));
}

static void agent_diff_ring_destroy(void *raw) {
    NoteDiffRing *r = (NoteDiffRing *)raw;
    if (!r) return;
    for (i32 i = 0; i < NOTE_DIFF_RING_CAP; ++i) {
        if (r->snaps[i].data) os_mem_free(r->snaps[i].data);
    }
    os_mem_free(r);
}

/* ---- Progressive HELP [topic] ---- */

typedef struct {
    const char *cat;
    const char *cmd;
    const char *syntax;
    const char *desc;
    const char *example;
    const char *ret;
} AgentHelpEntry;

static const AgentHelpEntry kAgentHelp[] = {
    /* files */
    { "files", "NEW", "NEW", "Open a new empty scratch tab", "NEW", "OK NEW tab=<idx>" },
    { "files", "OPEN", "OPEN <path>", "Open file replacing current tab (alias: PUT_OPEN)", "OPEN notes.md", "OK OPEN tab=<idx>" },
    { "files", "OPEN_NEW", "OPEN_NEW <path>", "Open file in a new tab (alias: PUT_OPEN_NEW)", "OPEN_NEW main.c", "OK OPEN_NEW tab=<idx>" },
    { "files", "SAVE", "SAVE", "Save active tab to disk", "SAVE", "OK SAVE" },
    { "files", "SAVE_AS", "SAVE_AS <path>", "Save active tab to a new path", "SAVE_AS /tmp/out.txt", "OK SAVE_AS" },
    { "files", "CLOSE", "CLOSE [idx]", "Close tab by index or active tab", "CLOSE 0", "OK CLOSE tab=<idx>" },
    { "files", "TAB", "TAB <idx>", "Switch active tab (alias: PUT_TAB)", "TAB 1", "OK TAB <idx>" },
    { "files", "PUT_TAB_ORDER", "PUT_TAB_ORDER <from> <to>", "Reorder tab from index to target index", "PUT_TAB_ORDER 2 0", "OK PUT_TAB_ORDER from=<a> to=<b> active=<c>" },
    { "files", "TABS", "TABS", "List all open tabs with gen (alias: GET_TABS)", "TABS", "TAB ... lines + OK TABS count=<N>" },
    { "files", "WITH_TAB", "WITH_TAB <idx> <cmd> [args...]", "Execute any command on tab <idx> without switching active tab (or pass tab=<idx>)", "WITH_TAB 1 GET_STATE", "command output for tab <idx>" },
    { "files", "RECENT", "RECENT", "List recent files and scratches", "RECENT", "RECENT ... lines + OK RECENT count=<N>" },
    /* read */
    { "read", "GET_STATE", "GET_STATE", "Inspect active tab, cursor, theme, settings, status", "GET_STATE", "key=val lines + OK GET_STATE" },
    { "read", "GET_CURSOR", "GET_CURSOR", "Get cursor byte offset, 1-based line/col, selection", "GET_CURSOR", "cursor/line/col/sel + OK GET_CURSOR" },
    { "read", "GET_LINE", "GET_LINE [line_1based]", "Read single line without line ending", "GET_LINE 1", "DATA_BEGIN..DATA_END + OK GET_LINE line=<L>" },
    { "read", "GET_LINES", "GET_LINES <start> <end> [numbered=1]", "Read 1-based line range, optionally prefixed with <ln>: ", "GET_LINES 1 20 numbered=1", "DATA_BEGIN..DATA_END + OK GET_LINES start=<S> end=<E> count=<N>" },
    { "read", "GET_VISIBLE", "GET_VISIBLE", "Read currently visible editor lines", "GET_VISIBLE", "top_line/end_line + DATA_BEGIN..DATA_END + OK GET_VISIBLE" },
    { "read", "GET_SCROLL", "GET_SCROLL", "Get vertical and horizontal scroll position", "GET_SCROLL", "top_line/top_subrow/scroll_x + OK GET_SCROLL" },
    { "read", "GET_SELECTION", "GET_SELECTION", "Read selected byte range and text", "GET_SELECTION", "SEL <lo> <hi> + DATA_BEGIN..DATA_END + OK GET_SELECTION" },
    { "read", "GET_MOUSE", "GET_MOUSE", "Get last mouse coordinates and window flag", "GET_MOUSE", "mouse_x/mouse_y/in_window + OK GET_MOUSE" },
    { "read", "GET_IDLE", "GET_IDLE", "Get real user input/edit idle ms, focus & typing state", "GET_IDLE", "idle_ms/edit_idle_ms/focused/typing + OK GET_IDLE" },
    { "read", "GET_WIDGET_TREE", "GET_WIDGET_TREE", "Dump UI widget rects and focus/popover state", "GET_WIDGET_TREE", "DATA_BEGIN..DATA_END + OK GET_WIDGET_TREE" },
    { "read", "GET_FRAME", "GET_FRAME <png_path> [x y w h | editor | toolbar | status | tabs]", "Capture full or cropped UI frame as PNG", "GET_FRAME /tmp/ed.png editor", "OK GET_FRAME path=<p> w=<w> h=<h> bytes=<N>" },
    { "read", "READ", "READ [start_line [end_line]]", "Read full document or 1-based line range (alias: GET_TEXT)", "READ 1 50", "DATA_BEGIN..DATA_END + OK READ bytes=<N>" },
    { "read", "GET_TEXT", "GET_TEXT [start_line [end_line]]", "Read full document or 1-based line range (alias for READ)", "GET_TEXT", "DATA_BEGIN..DATA_END + OK GET_TEXT bytes=<N>" },
    { "read", "READ_BYTES", "READ_BYTES <off> <len>", "Read raw byte slice at offset", "READ_BYTES 0 256", "DATA_BEGIN..DATA_END + OK READ_BYTES offset=<O> bytes=<N>" },
    { "read", "FIND_ALL", "FIND_ALL <query> [case=0|1] [max=N]", "Find all occurrences of query in active tab", "FIND_ALL \"TODO\" case=1", "MATCH lines + OK FIND_ALL count=<N>" },
    { "read", "LIST_COMMANDS", "LIST_COMMANDS", "List all palette/shortcut commands", "LIST_COMMANDS", "CMD lines + OK LIST_COMMANDS count=<N>" },
    /* edit */
    { "edit", "CURSOR", "CURSOR <off>", "Move cursor to byte offset (alias: PUT_CURSOR)", "CURSOR 0", "OK CURSOR <off>" },
    { "edit", "GOTO", "GOTO <line> [col]", "Move cursor to 1-based line and column", "GOTO 10 1", "OK GOTO line=<L> col=<C> cursor=<O>" },
    { "edit", "SELECT", "SELECT <lo> <hi>", "Select byte range [lo, hi]", "SELECT 0 10", "OK SELECT lo=<lo> hi=<hi>" },
    { "edit", "SELECT_ALL", "SELECT_ALL", "Select entire document", "SELECT_ALL", "OK SELECT_ALL lo=0 hi=<N>" },
    { "edit", "SELECT_LINE", "SELECT_LINE", "Select current line", "SELECT_LINE", "OK SELECT_LINE lo=<lo> hi=<hi>" },
    { "edit", "SELECT_LINES", "SELECT_LINES <start_line> <end_line>", "Select 1-based inclusive line range (before final newline)", "SELECT_LINES 23 26", "OK SELECT_LINES start=<S> end=<E> lo=<lo> hi=<hi>" },
    { "edit", "SELECT_POS", "SELECT_POS <l0> <c0> <l1> <c1>", "Select between 1-based line/UTF-8 col positions", "SELECT_POS 1 1 2 5", "OK SELECT_POS lo=<lo> hi=<hi>" },
    { "edit", "INSERT", "INSERT <text>", "Insert text at cursor (replaces selection)", "INSERT \"hello\"", "OK INSERT bytes=<N> cursor=<C>" },
    { "edit", "APPEND", "APPEND <text>", "Append text to end of document", "APPEND \"\\nmore\"", "OK APPEND bytes=<N> cursor=<C>" },
    { "edit", "PUT_TEXT", "PUT_TEXT <text>", "Replace entire document text (alias: SET_TEXT)", "PUT_TEXT @5\\nhello", "OK PUT_TEXT bytes=<N> cursor=<C>" },
    { "edit", "PUT_LINE", "PUT_LINE <line_1based> <text>", "Replace contents of a single line", "PUT_LINE 1 \"# Title\"", "OK PUT_LINE line=<L> bytes=<N>" },
    { "edit", "PUT_SELECTION", "PUT_SELECTION <text>", "Replace current selection with text", "PUT_SELECTION \"new\"", "OK PUT_SELECTION bytes=<N> cursor=<C>" },
    { "edit", "PUT_BYTES", "PUT_BYTES <off> <del_len> <text>", "Replace byte span [off, off+del_len) with text", "PUT_BYTES 0 4 \"int \"", "OK PUT_BYTES off=<O> bytes=<N>" },
    { "edit", "PUT_SCROLL", "PUT_SCROLL <line_1based> [scroll_x]", "Scroll viewport to top line and horizontal offset", "PUT_SCROLL 100 0", "OK PUT_SCROLL top_line=<L> scroll_x=<X>" },
    { "edit", "DELETE", "DELETE <off> <len>", "Delete len bytes starting at offset", "DELETE 0 5", "OK DELETE deleted=<N>" },
    { "edit", "DELETE_SEL", "DELETE_SEL", "Delete active selection", "DELETE_SEL", "OK DELETE_SEL deleted=<N>" },
    { "edit", "FIND", "FIND <q> [case=0|1] [prev=0|1]", "Find and select next or previous match", "FIND \"foo\" case=1", "OK FIND found=0|1 ..." },
    { "edit", "REPLACE", "REPLACE <q> <r> [case=0|1]", "Replace current match", "REPLACE \"old\" \"new\"", "OK REPLACE replaced=0|1" },
    { "edit", "REPLACE_ALL", "REPLACE_ALL <q> <r> [case=0|1]", "Replace all matches in document", "REPLACE_ALL \"old\" \"new\"", "OK REPLACE_ALL count=<N>" },
    { "edit", "UNDO", "UNDO", "Undo last edit or atomic patch group", "UNDO", "OK UNDO applied=0|1" },
    { "edit", "REDO", "REDO", "Redo last undone edit group", "REDO", "OK REDO applied=0|1" },
    { "edit", "PATCH_BEGIN", "PATCH_BEGIN", "Start atomic multi-span patch transaction", "PATCH_BEGIN", "OK PATCH_BEGIN" },
    { "edit", "SPAN", "SPAN <line> <col0> <col1> <payload>", "Queue 1-based line, 0-based byte col replacement", "SPAN 2 0 3 \"bar\"", "OK SPAN idx=<i> off0=<a0> off1=<a1>" },
    { "edit", "SPAN_BYTES", "SPAN_BYTES <off0> <off1> <payload>", "Queue byte-range [off0, off1] replacement", "SPAN_BYTES 10 15 \"world\"", "OK SPAN_BYTES idx=<i> off0=<a0> off1=<a1>" },
    { "edit", "PATCH_END", "PATCH_END", "Validate, apply all spans descending in 1 undo group", "PATCH_END", "OK PATCH spans=<N> gen=<G> bytes=<B>" },
    { "edit", "TOGGLE_CHECKBOX", "TOGGLE_CHECKBOX [line_1based]", "Toggle Markdown task checkbox on line", "TOGGLE_CHECKBOX 3", "OK TOGGLE_CHECKBOX line=<L> toggled=0|1" },
    { "edit", "EMBED_IMAGE", "EMBED_IMAGE <path>", "Insert Markdown image link at cursor", "EMBED_IMAGE img.png", "OK EMBED_IMAGE" },
    /* overlays */
    { "overlays", "OVERLAY_ADD", "OVERLAY_ADD <line> [col0 col1] [info|warn|err|hint] [\"<label>\"] [author=<name>]", "Add sticky diagnostic overlay/hint (alias: ADD_OVERLAY)", "OVERLAY_ADD 5 0 8 warn \"Check\" author=\"Helium\"", "OK OVERLAY_ADD idx=<i> count=<N>" },
    { "overlays", "OVERLAY_MARK_ALL", "OVERLAY_MARK_ALL <query> [case=0|1] [kind] [\"<label>\"] [author=<name>]", "Highlight all matches with sticky overlays", "OVERLAY_MARK_ALL \"TODO\" warn \"Fix\" author=\"Claude\"", "OK OVERLAY_MARK_ALL count=<N>" },
    { "overlays", "OVERLAY_REMOVE", "OVERLAY_REMOVE <idx | author=<name>>", "Remove one overlay by index or all overlays by author", "OVERLAY_REMOVE author=\"Helium\"", "OK OVERLAY_REMOVE [removed=<N>] count=<R>" },
    { "overlays", "OVERLAY_NEXT", "OVERLAY_NEXT", "Jump to next overlay", "OVERLAY_NEXT", "OK OVERLAY_NEXT cur=<i> count=<N>" },
    { "overlays", "OVERLAY_PREV", "OVERLAY_PREV", "Jump to previous overlay", "OVERLAY_PREV", "OK OVERLAY_PREV cur=<i> count=<N>" },
    { "overlays", "OVERLAY_GOTO", "OVERLAY_GOTO <idx>", "Jump to specific overlay index", "OVERLAY_GOTO 0", "OK OVERLAY_GOTO cur=<i> count=<N>" },
    { "overlays", "OVERLAY_CLEAR", "OVERLAY_CLEAR", "Clear all overlays", "OVERLAY_CLEAR", "OK OVERLAY_CLEAR" },
    { "overlays", "GET_OVERLAYS", "GET_OVERLAYS", "List all active overlays", "GET_OVERLAYS", "OVERLAY lines + OK GET_OVERLAYS count=<N> cur=<i>" },
    /* input */
    { "input", "INPUT_CLICK", "INPUT_CLICK <x> <y> [left|middle|right]", "Inject synthetic mouse press + next-frame release", "INPUT_CLICK 200 120 left", "OK INPUT_CLICK x=<x> y=<y> btn=<b>" },
    { "input", "INPUT_MOVE", "INPUT_MOVE <x> <y>", "Inject synthetic mouse hover position", "INPUT_MOVE 150 60", "OK INPUT_MOVE x=<x> y=<y>" },
    { "input", "INPUT_SCROLL", "INPUT_SCROLL <dx> <dy>", "Inject synthetic scroll wheel delta", "INPUT_SCROLL 0 -3", "OK INPUT_SCROLL dx=<dx> dy=<dy>" },
    { "input", "INPUT_KEY", "INPUT_KEY <key> [mods]", "Inject key event (mods: ctrl, shift, alt)", "INPUT_KEY S ctrl", "OK INPUT_KEY key=<k> mods=<m>" },
    { "input", "INPUT_TEXT", "INPUT_TEXT <payload>", "Inject UTF-8 text input into focused widget", "INPUT_TEXT \"hello\"", "OK INPUT_TEXT bytes=<N>" },
    /* diff */
    { "diff", "MARK", "MARK", "Save document diff mark (up to 8 per tab, max 2 MiB)", "MARK", "OK MARK gen=<G> lines=<L> bytes=<B>" },
    { "diff", "GET_DIFF", "GET_DIFF [since_gen]", "Diff current document against mark (or instant 0 if gen matches)", "GET_DIFF", "OK DIFF from_gen=<g0> to_gen=<g1> changes=<K> + hunks" },
    { "diff", "DIFF_TABS", "DIFF_TABS <tabA> <tabB>", "Open Diff mode comparing two open tabs", "DIFF_TABS 0 1", "OK DIFF_TABS hunks=<H> added=<A> removed=<R> modified=<M>" },
    { "diff", "DIFF_OPEN", "DIFF_OPEN <pathA> <pathB>", "Open Diff mode comparing two files on disk", "DIFF_OPEN a.txt b.txt", "OK DIFF_OPEN hunks=<H> added=<A> removed=<R> modified=<M>" },
    { "diff", "DIFF_SAVED", "DIFF_SAVED", "Compare target tab against its saved version on disk", "DIFF_SAVED", "OK DIFF_SAVED hunks=<H> added=<A> removed=<R> modified=<M>" },
    { "diff", "DIFF_CLIPBOARD", "DIFF_CLIPBOARD", "Compare target tab against current clipboard text", "DIFF_CLIPBOARD", "OK DIFF_CLIPBOARD hunks=<H> added=<A> removed=<R> modified=<M>" },
    { "diff", "DIFF_CLOSE", "DIFF_CLOSE", "Exit Diff / Compare mode", "DIFF_CLOSE", "OK DIFF_CLOSE" },
    { "diff", "DIFF_NEXT", "DIFF_NEXT", "Jump to next diff hunk", "DIFF_NEXT", "OK DIFF_NEXT hunk=<cur> count=<H>" },
    { "diff", "DIFF_PREV", "DIFF_PREV", "Jump to previous diff hunk", "DIFF_PREV", "OK DIFF_PREV hunk=<cur> count=<H>" },
    { "diff", "DIFF_SET", "DIFF_SET [unified=0|1] [ignore_ws=0|1] [changes_only=0|1]", "Configure Diff view options", "DIFF_SET unified=1 ignore_ws=1", "OK DIFF_SET unified=<U> ignore_ws=<W> changes_only=<C> hunks=<H>" },
    { "diff", "DIFF_APPLY", "DIFF_APPLY <hunk_idx> <ltr|rtl>", "Merge diff hunk left-to-right or right-to-left", "DIFF_APPLY 0 ltr", "OK DIFF_APPLY hunk=<i> dir=<d> hunks=<H>" },
    { "diff", "GET_DIFF_VIEW", "GET_DIFF_VIEW", "Inspect active Diff view state, options, stats and titles", "GET_DIFF_VIEW", "key=val lines + OK GET_DIFF_VIEW" },
    /* checkpoint */
    { "checkpoint", "CHECKPOINT", "CHECKPOINT [tab|app] [name]", "Save tab-level (or app) savepoint with doc, cursor, scroll & overlays", "CHECKPOINT before_edit", "OK CHECKPOINT id=<id> scope=tab tab=<i> gen=<G> bytes=<B> name=\"<n>\"" },
    { "checkpoint", "CHECKPOINT_APP", "CHECKPOINT_APP [name]", "Save whole-app savepoint (all tabs, overlays, view settings)", "CHECKPOINT_APP workspace", "OK CHECKPOINT_APP id=<id> scope=app tabs=<N> active=<A> bytes=<B> name=\"<n>\"" },
    { "checkpoint", "RESTORE", "RESTORE [name|id]", "Restore tab savepoint (undoable) or app savepoint if matched", "RESTORE before_edit", "OK RESTORE id=<id> scope=tab tab=<i> bytes=<B>" },
    { "checkpoint", "RESTORE_APP", "RESTORE_APP [name|id]", "Restore whole-app savepoint (tabs, docs, overlays, view settings)", "RESTORE_APP workspace", "OK RESTORE_APP id=<id> tabs=<N> active=<A>" },
    { "checkpoint", "CHECKPOINTS", "CHECKPOINTS", "List saved tab and app checkpoints (alias: GET_CHECKPOINTS)", "CHECKPOINTS", "CKPT lines + OK CHECKPOINTS count=<N>" },
    { "checkpoint", "CHECKPOINT_DROP", "CHECKPOINT_DROP <name|id|all>", "Delete matching checkpoint or all (alias: DROP_CHECKPOINT)", "CHECKPOINT_DROP all", "OK CHECKPOINT_DROP dropped=<N> remaining=<R>" },
    /* settings */
    { "settings", "SET", "SET <key> <val>", "Change setting (alias: PUT_SETTING)", "SET theme light", "OK SET <key>" },
    { "settings", "CMD", "CMD <id|label>", "Execute built-in command by id or label", "CMD \"Toggle Word Wrap\"", "OK CMD id=<id>" },
    { "settings", "HELP", "HELP [category|command]", "Show progressive command help", "HELP edit", "help text + OK HELP" },
    { "settings", "QUIT", "QUIT", "Request NoteDesk exit", "QUIT", "OK QUIT" },
};

static const char *agent_help_resolve_alias(Str q) {
    if (agent_is(q, "PUT_OPEN")) return "OPEN";
    if (agent_is(q, "PUT_OPEN_NEW")) return "OPEN_NEW";
    if (agent_is(q, "PUT_TAB")) return "TAB";
    if (agent_is(q, "GET_TABS")) return "TABS";
    if (agent_is(q, "PUT_CURSOR")) return "CURSOR";
    if (agent_is(q, "SET_TEXT")) return "PUT_TEXT";
    if (agent_is(q, "PUT_SETTING")) return "SET";
    if (agent_is(q, "ADD_OVERLAY")) return "OVERLAY_ADD";
    if (agent_is(q, "GET_CHECKPOINTS")) return "CHECKPOINTS";
    if (agent_is(q, "DROP_CHECKPOINT")) return "CHECKPOINT_DROP";
    return 0;
}

static i32 agent_cmd_help(AgentCtx *c) {
    static const char *const kCats[] = {
        "files", "read", "edit", "overlays", "input", "diff", "checkpoint", "settings"
    };
    if (c->argc < 2) {
        sb_cstr(c->out,
                "NoteDesk Agent Protocol — Progressive Help\n"
                "Categories: files, read, edit, overlays, input, diff, checkpoint, settings\n"
                "Tip: HELP <category> for commands, HELP <command> for details.\n"
                "Framing: ';' or '\\n' separated, END-terminated; raw binary literal: @<N>\\n<N bytes>.\n"
                "Raw strings: use '...' ('' -> ') or r\"...\" (or @<N>) for Windows paths to avoid \\n/\\t escapes.\n"
                "Tab scoping: prefix 'WITH_TAB <idx> <cmd...>' or pass 'tab=<idx>' without stealing focus.\n"
                "OK HELP\n");
        return 1;
    }
    Str topic = c->argv[1];
    for (isize ci = 0; ci < countof(kCats); ++ci) {
        if (!agent_is(topic, kCats[ci])) continue;
        sb_fmt(c->out, "Category: %s\n", kCats[ci]);
        for (isize i = 0; i < countof(kAgentHelp); ++i) {
            if (cstr_eq(kAgentHelp[i].cat, kCats[ci])) {
                sb_fmt(c->out, "  %-18s %s\n", kAgentHelp[i].cmd, kAgentHelp[i].syntax);
            }
        }
        sb_fmt(c->out, "OK HELP topic=%s\n", kCats[ci]);
        return 1;
    }
    const char *alias = agent_help_resolve_alias(topic);
    Str lookup = alias ? str_from_cstr(alias) : topic;
    for (isize i = 0; i < countof(kAgentHelp); ++i) {
        if (!agent_is(lookup, kAgentHelp[i].cmd)) continue;
        sb_fmt(c->out, "Command: %s [%s]\n  Syntax:  %s\n  Desc:    %s\n  Example: %s\n  Returns: %s\nOK HELP topic=%s\n",
               kAgentHelp[i].cmd, kAgentHelp[i].cat, kAgentHelp[i].syntax,
               kAgentHelp[i].desc, kAgentHelp[i].example, kAgentHelp[i].ret, kAgentHelp[i].cmd);
        return 1;
    }
    return agent_err(c->out, "HELP", "unknown topic; try HELP for categories");
}

/* ---- Synthetic Input Injection (INPUT_*) ---- */

static b32 agent_parse_mod_token(Str tok, u32 *io_mods) {
    tok = str_trim(tok);
    if (tok.len <= 0 || agent_is(tok, "none") || agent_is(tok, "0")) return 1;
    if (agent_is(tok, "ctrl") || agent_is(tok, "control")) {
        *io_mods |= OS_MOD_CTRL;
        return 1;
    }
    if (agent_is(tok, "shift")) {
        *io_mods |= OS_MOD_SHIFT;
        return 1;
    }
    if (agent_is(tok, "alt") || agent_is(tok, "meta")) {
        *io_mods |= OS_MOD_ALT;
        return 1;
    }
    return 0;
}

static b32 agent_parse_mods(Str s, u32 *out_mods) {
    u32 mods = 0;
    isize pos = 0;
    while (pos < s.len) {
        isize start = pos;
        while (pos < s.len && s.data[pos] != '+' && s.data[pos] != ',' && s.data[pos] != '|') pos++;
        if (!agent_parse_mod_token(str_slice(s, start, pos), &mods)) return 0;
        if (pos < s.len) pos++;
    }
    *out_mods = mods;
    return 1;
}

static OS_Key agent_parse_key_name(Str s) {
    static const AgentEnumMap kKeyNames[] = {
        { "enter", OS_KEY_RETURN }, { "return", OS_KEY_RETURN },
        { "escape", OS_KEY_ESCAPE }, { "esc", OS_KEY_ESCAPE },
        { "tab", OS_KEY_TAB }, { "backspace", OS_KEY_BACKSPACE }, { "bs", OS_KEY_BACKSPACE },
        { "delete", OS_KEY_DELETE }, { "del", OS_KEY_DELETE },
        { "left", OS_KEY_LEFT }, { "right", OS_KEY_RIGHT },
        { "up", OS_KEY_UP }, { "down", OS_KEY_DOWN },
        { "home", OS_KEY_HOME }, { "end", OS_KEY_END },
        { "pageup", OS_KEY_PAGE_UP }, { "pgup", OS_KEY_PAGE_UP }, { "page_up", OS_KEY_PAGE_UP },
        { "pagedown", OS_KEY_PAGE_DOWN }, { "pgdn", OS_KEY_PAGE_DOWN }, { "page_down", OS_KEY_PAGE_DOWN },
        { "f1", OS_KEY_F1 }, { "f3", OS_KEY_F3 }, { "f5", OS_KEY_F5 }, { "f7", OS_KEY_F7 }, { "f11", OS_KEY_F11 },
        { "plus", OS_KEY_PLUS }, { "+", OS_KEY_PLUS }, { "=", OS_KEY_PLUS },
        { "minus", OS_KEY_MINUS }, { "-", OS_KEY_MINUS },
        { "0", OS_KEY_ZERO }, { "zero", OS_KEY_ZERO },
        { "slash", OS_KEY_SLASH }, { "/", OS_KEY_SLASH },
        { "lbracket", OS_KEY_LBRACKET }, { "[", OS_KEY_LBRACKET },
        { "rbracket", OS_KEY_RBRACKET }, { "]", OS_KEY_RBRACKET },
    };
    s = str_trim(s);
    if (s.len == 1) {
        u8 ch = ascii_lower(s.data[0]);
        if (ch >= 'a' && ch <= 'z') return (OS_Key)(OS_KEY_A + (u32)(ch - 'a'));
    }
    for (isize i = 0; i < countof(kKeyNames); ++i) {
        if (agent_is(s, kKeyNames[i].name)) return (OS_Key)kKeyNames[i].val;
    }
    return OS_KEY_NONE;
}

static i32 agent_cmd_input(AgentCtx *c) {
    Str cmd = c->argv[0];
    NoteApp *app = c->app;
    if (agent_is(cmd, "INPUT_CLICK")) {
        i64 x = 0;
        i64 y = 0;
        if (c->argc < NOTE_AGENT_ARG_THREE || !str_parse_i64(c->argv[1], &x) ||
            !str_parse_i64(c->argv[2], &y)) {
            return agent_err(c->out, "INPUT_CLICK", "invalid coordinates");
        }
        i32 btn = (i32)OS_MBTN_LEFT;
        const char *bname = "left";
        if (c->argc >= NOTE_AGENT_ARG_FOUR) {
            if (agent_is(c->argv[NOTE_AGENT_ARG_THREE], "left")) {
                btn = (i32)OS_MBTN_LEFT;
                bname = "left";
            } else if (agent_is(c->argv[NOTE_AGENT_ARG_THREE], "middle")) {
                btn = (i32)OS_MBTN_MIDDLE;
                bname = "middle";
            } else if (agent_is(c->argv[NOTE_AGENT_ARG_THREE], "right")) {
                btn = (i32)OS_MBTN_RIGHT;
                bname = "right";
            } else {
                return agent_err(c->out, "INPUT_CLICK", "invalid button");
            }
        }
        app->synth_inp.mouse_x = (i32)x;
        app->synth_inp.mouse_y = (i32)y;
        app->synth_inp.mouse_in_window = 1;
        app->synth_inp.focused = 1;
        app->synth_inp.btn_pressed[btn] = 1;
        app->synth_inp.btn_down[btn] = 1;
        app->synth_click_release_pending = 1;
        app->synth_click_btn = btn;
        app->synth_click_x = (i32)x;
        app->synth_click_y = (i32)y;
        app->has_synth_mouse = 1;
        app->synth_mouse_x = (i32)x;
        app->synth_mouse_y = (i32)y;
        app->has_synth_inp = 1;
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK INPUT_CLICK x=%d y=%d btn=%s\n", (i32)x, (i32)y, bname);
        return 1;
    }
    if (agent_is(cmd, "INPUT_MOVE")) {
        i64 x = 0;
        i64 y = 0;
        if (c->argc < NOTE_AGENT_ARG_THREE || !str_parse_i64(c->argv[1], &x) ||
            !str_parse_i64(c->argv[2], &y)) {
            return agent_err(c->out, "INPUT_MOVE", "invalid coordinates");
        }
        app->synth_inp.mouse_x = (i32)x;
        app->synth_inp.mouse_y = (i32)y;
        app->synth_inp.mouse_in_window = 1;
        app->has_synth_mouse = 1;
        app->synth_mouse_x = (i32)x;
        app->synth_mouse_y = (i32)y;
        app->has_synth_inp = 1;
        app->immediate_redraw = 1;
        sb_fmt(c->out, "OK INPUT_MOVE x=%d y=%d\n", (i32)x, (i32)y);
        return 1;
    }
    if (agent_is(cmd, "INPUT_SCROLL")) {
        f32 dx = 0.0f;
        f32 dy = 0.0f;
        if (c->argc < NOTE_AGENT_ARG_THREE || !str_parse_f32(c->argv[1], &dx) ||
            !str_parse_f32(c->argv[2], &dy)) {
            return agent_err(c->out, "INPUT_SCROLL", "invalid delta");
        }
        app->synth_inp.scroll_x += dx;
        app->synth_inp.scroll_y += dy;
        app->has_synth_inp = 1;
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK INPUT_SCROLL dx=%.2f dy=%.2f\n", (f64)dx, (f64)dy);
        return 1;
    }
    if (agent_is(cmd, "INPUT_KEY")) {
        if (c->argc < 2) return agent_err(c->out, "INPUT_KEY", "missing key");
        u32 mods = 0;
        Str key_tok = c->argv[1];
        if (c->argc >= NOTE_AGENT_ARG_THREE) {
            if (!agent_parse_mods(c->argv[2], &mods)) {
                return agent_err(c->out, "INPUT_KEY", "invalid modifiers");
            }
        } else if (key_tok.len > 1 && str_find(key_tok, STR("+")) >= 0) {
            isize last_p = IDX_NONE;
            for (isize i = 0; i < key_tok.len; ++i) {
                if (key_tok.data[i] == '+') last_p = i;
            }
            if (last_p > 0 && last_p + 1 < key_tok.len) {
                if (!agent_parse_mods(str_slice(key_tok, 0, last_p), &mods)) {
                    return agent_err(c->out, "INPUT_KEY", "invalid modifiers");
                }
                key_tok = str_slice(key_tok, last_p + 1, key_tok.len);
            }
        }
        OS_Key key = agent_parse_key_name(key_tok);
        if (key == OS_KEY_NONE) return agent_err(c->out, "INPUT_KEY", "unknown key");
        if (app->synth_inp.key_count >= OS_INPUT_KEY_CAP) {
            return agent_err(c->out, "INPUT_KEY", "key queue full");
        }
        app->synth_inp.keys[app->synth_inp.key_count].key = key;
        app->synth_inp.keys[app->synth_inp.key_count].mods = mods;
        app->synth_inp.key_count++;
        app->synth_inp.mods |= mods;
        app->synth_inp.focused = 1;
        app->has_synth_inp = 1;
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK INPUT_KEY key=%u mods=%u\n", (u32)key, mods);
        return 1;
    }
    if (agent_is(cmd, "INPUT_TEXT")) {
        if (c->argc < 2) return agent_err(c->out, "INPUT_TEXT", "missing text");
        Str payload = c->argv[1];
        isize avail = (isize)OS_INPUT_TEXT_CAP - app->synth_inp.text_len;
        isize take = isize_clamp(0, payload.len, avail);
        if (take > 0) {
            mem_copy(app->synth_inp.text_utf8 + app->synth_inp.text_len, payload.data, (usize)take);
            app->synth_inp.text_len += take;
        }
        app->synth_inp.focused = 1;
        app->has_synth_inp = 1;
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK INPUT_TEXT bytes=%lld\n", (i64)take);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

/* ---- Checkpoints (MARK), Line Diff (GET_DIFF) & Numbered Lines (GET_LINES) ---- */

typedef struct {
    Str line;
    u64 hash;
} AgentDiffLine;

static b32 agent_split_diff_lines(const u8 *data, isize len,
                                  AgentDiffLine **out_arr, i32 *out_cnt) {
    *out_arr = 0;
    *out_cnt = 0;
    if (!data || len <= 0) return 1;
    i32 cap = NOTE_DIFF_LINE_INIT;
    i32 cnt = 0;
    AgentDiffLine *arr = (AgentDiffLine *)os_mem_alloc((usize)cap * sizeof(AgentDiffLine));
    if (!arr) return 0;
    isize pos = 0;
    while (pos < len) {
        isize start = pos;
        while (pos < len && data[pos] != '\n') pos++;
        isize end = pos;
        if (end > start && data[end - 1] == '\r') end--;
        if (cnt >= cap) {
            i32 ncap = cap * NOTE_DIFF_GROW;
            AgentDiffLine *na = (AgentDiffLine *)os_mem_realloc(arr, (usize)ncap * sizeof(AgentDiffLine));
            if (!na) {
                os_mem_free(arr);
                return 0;
            }
            arr = na;
            cap = ncap;
        }
        Str ls = str_make(data + start, end - start);
        arr[cnt].line = ls;
        arr[cnt].hash = hash64_str(ls);
        cnt++;
        if (pos < len && data[pos] == '\n') pos++;
    }
    *out_arr = arr;
    *out_cnt = cnt;
    return 1;
}

static b32 agent_diff_line_eq(const AgentDiffLine *a, const AgentDiffLine *b) {
    return a->hash == b->hash && str_eq(a->line, b->line);
}

static void agent_diff_emit_line(StrBuf *db, char sign, i32 ln_1based, Str text, i32 *changes) {
    sb_fmt(db, "%c%d: %.*s\n", sign, ln_1based, (i32)text.len, text.cdata);
    (*changes)++;
}

static void agent_diff_mid_lcs(const AgentDiffLine *a, i32 a0, i32 m,
                               const AgentDiffLine *b, i32 b0, i32 n,
                               StrBuf *db, i32 *changes) {
    i32 cols = n + 1;
    i32 *dp = (i32 *)os_mem_calloc((usize)(m + 1) * (usize)cols, sizeof(i32));
    if (!dp) return;
    for (i32 i = m - 1; i >= 0; --i) {
        for (i32 j = n - 1; j >= 0; --j) {
            if (agent_diff_line_eq(&a[a0 + i], &b[b0 + j])) {
                dp[i * cols + j] = dp[(i + 1) * cols + (j + 1)] + 1;
            } else {
                i32 d1 = dp[(i + 1) * cols + j];
                i32 d2 = dp[i * cols + (j + 1)];
                dp[i * cols + j] = (d1 >= d2) ? d1 : d2;
            }
        }
    }
    i32 i = 0;
    i32 j = 0;
    while (i < m || j < n) {
        if (i < m && j < n && agent_diff_line_eq(&a[a0 + i], &b[b0 + j])) {
            i++;
            j++;
        } else if (i < m && (j == n || dp[(i + 1) * cols + j] >= dp[i * cols + (j + 1)])) {
            agent_diff_emit_line(db, '-', a0 + i + 1, a[a0 + i].line, changes);
            i++;
        } else {
            agent_diff_emit_line(db, '+', b0 + j + 1, b[b0 + j].line, changes);
            j++;
        }
    }
    os_mem_free(dp);
}

static void agent_diff_mid_window(const AgentDiffLine *a, i32 a0, i32 m,
                                  const AgentDiffLine *b, i32 b0, i32 n,
                                  StrBuf *db, i32 *changes) {
    i32 i = 0;
    i32 j = 0;
    while (i < m || j < n) {
        if (i < m && j < n && agent_diff_line_eq(&a[a0 + i], &b[b0 + j])) {
            i++;
            j++;
            continue;
        }
        i32 best_ai = IDX_NONE;
        i32 best_bj = IDX_NONE;
        i32 best_cost = NOTE_DIFF_WIN_RAD * NOTE_DIFF_GROW + 1;
        i32 lim_i = i32_min(m, i + NOTE_DIFF_WIN_RAD);
        i32 lim_j = i32_min(n, j + NOTE_DIFF_WIN_RAD);
        for (i32 ti = i; ti < lim_i; ++ti) {
            for (i32 tj = j; tj < lim_j; ++tj) {
                i32 cost = (ti - i) + (tj - j);
                if (cost >= best_cost) break;
                if (agent_diff_line_eq(&a[a0 + ti], &b[b0 + tj])) {
                    best_cost = cost;
                    best_ai = ti;
                    best_bj = tj;
                    break;
                }
            }
        }
        if (best_ai >= 0) {
            while (i < best_ai) {
                agent_diff_emit_line(db, '-', a0 + i + 1, a[a0 + i].line, changes);
                i++;
            }
            while (j < best_bj) {
                agent_diff_emit_line(db, '+', b0 + j + 1, b[b0 + j].line, changes);
                j++;
            }
        } else {
            if (i < m) {
                agent_diff_emit_line(db, '-', a0 + i + 1, a[a0 + i].line, changes);
                i++;
            }
            if (j < n) {
                agent_diff_emit_line(db, '+', b0 + j + 1, b[b0 + j].line, changes);
                j++;
            }
        }
    }
}

static i32 agent_cmd_diff_lines(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    if (agent_is(cmd, "MARK")) {
        if (!tab) return agent_err(c->out, "MARK", "no active tab");
        if (tab->doc.total_bytes > (i64)NOTE_DIFF_MAX_BYTES) {
            return agent_err(c->out, "MARK", "document exceeds 2 MiB checkpoint limit");
        }
        NoteDiffRing *ring = (NoteDiffRing *)tab->diff_snaps;
        if (!ring) {
            ring = (NoteDiffRing *)os_mem_calloc(1, sizeof(NoteDiffRing));
            if (!ring) return agent_err(c->out, "MARK", "out of memory");
            ring->destroy = agent_diff_ring_destroy;
            tab->diff_snaps = ring;
        }
        isize blen = (isize)tab->doc.total_bytes;
        u8 *buf = 0;
        if (blen > 0) {
            buf = (u8 *)os_mem_alloc((usize)blen);
            if (!buf) return agent_err(c->out, "MARK", "out of memory");
            (void)doc_read_bytes(&tab->doc, 0, buf, (i64)blen);
        }
        i32 slot = ring->head;
        ring->head = (ring->head + 1) % NOTE_DIFF_RING_CAP;
        if (ring->count < NOTE_DIFF_RING_CAP) ring->count++;
        if (ring->snaps[slot].data) os_mem_free(ring->snaps[slot].data);
        ring->snaps[slot].gen = tab->doc.edit_gen;
        ring->snaps[slot].data = buf;
        ring->snaps[slot].len = blen;
        ring->snaps[slot].lines = doc_total_lines(&tab->doc);
        sb_fmt(c->out, "OK MARK gen=%llu lines=%lld bytes=%lld\n",
               (u64)tab->doc.edit_gen, (i64)ring->snaps[slot].lines, (i64)blen);
        return 1;
    }
    if (agent_is(cmd, "GET_DIFF")) {
        if (!tab) return agent_err(c->out, "GET_DIFF", "no active tab");
        i64 want_gen = IDX_NONE;
        if (c->argc >= 2) {
            if (!str_parse_i64(c->argv[1], &want_gen) || want_gen < 0) {
                return agent_err(c->out, "GET_DIFF", "invalid generation");
            }
            if ((u64)want_gen == tab->doc.edit_gen) {
                sb_fmt(c->out, "OK DIFF from_gen=%llu to_gen=%llu changes=0\n",
                       (u64)want_gen, (u64)tab->doc.edit_gen);
                return 1;
            }
        }
        NoteDiffRing *ring = (NoteDiffRing *)tab->diff_snaps;
        if (!ring || ring->count <= 0) {
            return agent_err(c->out, "GET_DIFF", "no checkpoint; call MARK first");
        }
        const NoteDiffSnap *snap = 0;
        if (want_gen >= 0) {
            for (i32 k = 0; k < ring->count; ++k) {
                i32 idx = (ring->head - 1 - k + NOTE_DIFF_RING_CAP * NOTE_DIFF_GROW) % NOTE_DIFF_RING_CAP;
                if (ring->snaps[idx].gen == (u64)want_gen) {
                    snap = &ring->snaps[idx];
                    break;
                }
            }
            if (!snap) return agent_err(c->out, "GET_DIFF", "checkpoint gen not found");
        } else {
            i32 idx = (ring->head - 1 + NOTE_DIFF_RING_CAP) % NOTE_DIFF_RING_CAP;
            snap = &ring->snaps[idx];
        }
        if (tab->doc.total_bytes > (i64)NOTE_DIFF_MAX_BYTES) {
            return agent_err(c->out, "GET_DIFF", "document exceeds 2 MiB diff limit");
        }
        isize clen = (isize)tab->doc.total_bytes;
        u8 *cbuf = (clen > 0) ? (u8 *)os_mem_alloc((usize)clen) : 0;
        if (clen > 0 && !cbuf) return agent_err(c->out, "GET_DIFF", "out of memory");
        if (clen > 0) (void)doc_read_bytes(&tab->doc, 0, cbuf, (i64)clen);
        if (clen == snap->len && (clen == 0 || mem_eq(cbuf, snap->data, (usize)clen))) {
            os_mem_free(cbuf);
            sb_fmt(c->out, "OK DIFF from_gen=%llu to_gen=%llu changes=0\n",
                   (u64)snap->gen, (u64)tab->doc.edit_gen);
            return 1;
        }
        AgentDiffLine *old_ln = 0;
        AgentDiffLine *new_ln = 0;
        i32 old_n = 0;
        i32 new_n = 0;
        char *diff_mem = (char *)os_mem_alloc((usize)NOTE_DIFF_OUT_CAP);
        b32 ok_sp = diff_mem &&
                    agent_split_diff_lines(snap->data, snap->len, &old_ln, &old_n) &&
                    agent_split_diff_lines(cbuf, clen, &new_ln, &new_n);
        if (!ok_sp) {
            os_mem_free(diff_mem);
            os_mem_free(old_ln);
            os_mem_free(new_ln);
            os_mem_free(cbuf);
            return agent_err(c->out, "GET_DIFF", "out of memory");
        }
        i32 pre = 0;
        while (pre < old_n && pre < new_n && agent_diff_line_eq(&old_ln[pre], &new_ln[pre])) pre++;
        i32 old_end = old_n;
        i32 new_end = new_n;
        while (old_end > pre && new_end > pre &&
               agent_diff_line_eq(&old_ln[old_end - 1], &new_ln[new_end - 1])) {
            old_end--;
            new_end--;
        }
        StrBuf db = sb_from_buf(diff_mem, NOTE_DIFF_OUT_CAP);
        i32 changes = 0;
        i32 m = old_end - pre;
        i32 n = new_end - pre;
        if ((i64)m * (i64)n <= (i64)NOTE_DIFF_LCS_CELLS) {
            agent_diff_mid_lcs(old_ln, pre, m, new_ln, pre, n, &db, &changes);
        } else {
            agent_diff_mid_window(old_ln, pre, m, new_ln, pre, n, &db, &changes);
        }
        sb_fmt(c->out, "OK DIFF from_gen=%llu to_gen=%llu changes=%d\n",
               (u64)snap->gen, (u64)tab->doc.edit_gen, changes);
        if (db.len > 0) sb_str(c->out, str_make(db.buf, db.len));
        os_mem_free(diff_mem);
        os_mem_free(old_ln);
        os_mem_free(new_ln);
        os_mem_free(cbuf);
        return 1;
    }
    if (agent_is(cmd, "GET_LINES")) {
        i64 sl = 1;
        i64 el = 1;
        if (!tab || c->argc < NOTE_AGENT_ARG_THREE ||
            !str_parse_i64(c->argv[1], &sl) || !str_parse_i64(c->argv[2], &el)) {
            return agent_err(c->out, "GET_LINES", "invalid line range");
        }
        b32 numbered = 0;
        if (c->argc >= NOTE_AGENT_ARG_FOUR) {
            Str opt = c->argv[NOTE_AGENT_ARG_THREE];
            Cut kv = str_cut(opt, '=');
            if (kv.ok && agent_is(kv.head, "numbered")) {
                if (!agent_parse_bool(kv.tail, &numbered)) {
                    return agent_err(c->out, "GET_LINES", "invalid numbered option");
                }
            } else if (agent_is(opt, "numbered") || agent_parse_bool(opt, &numbered)) {
                if (agent_is(opt, "numbered")) numbered = 1;
            } else {
                return agent_err(c->out, "GET_LINES", "invalid option");
            }
        }
        i64 total = doc_total_lines(&tab->doc);
        if (total <= 0) {
            (void)agent_emit_str_data(c->out, STR_EMPTY);
            sb_cstr(c->out, "OK GET_LINES start=0 end=0 count=0\n");
            return 1;
        }
        sl = i64_clamp(1, sl, total);
        el = i64_clamp(sl, el, total);
        i64 cnt = el - sl + 1;
        if (!numbered) {
            i64 off = doc_offset_from_line(&tab->doc, sl - 1);
            i64 lnext = 0;
            doc_line_bounds(&tab->doc, el - 1, 0, 0, &lnext);
            i64 len = (lnext > off) ? (lnext - off) : 0;
            (void)agent_emit_data(c->out, &tab->doc, off, i64_min(len, (i64)NOTE_AGENT_READ_MAX));
            sb_fmt(c->out, "OK GET_LINES start=%lld end=%lld count=%lld\n", (i64)sl, (i64)el, (i64)cnt);
            return 1;
        }
        char *out_buf = (char *)os_mem_alloc((usize)NOTE_LINES_OUT_CAP);
        u8 *lbuf = (u8 *)os_mem_alloc((usize)NOTE_LINE_READ_CAP);
        if (!out_buf || !lbuf) {
            os_mem_free(out_buf);
            os_mem_free(lbuf);
            return agent_err(c->out, "GET_LINES", "out of memory");
        }
        StrBuf lb = sb_from_buf(out_buf, NOTE_LINES_OUT_CAP);
        for (i64 ln = sl; ln <= el; ++ln) {
            if (lb.len + NOTE_LINES_PAD >= lb.cap) break;
            i64 got = doc_read_line(&tab->doc, ln - 1, lbuf, NOTE_LINE_READ_CAP, 0, 0);
            sb_fmt(&lb, "%lld: %.*s\n", (i64)ln, (i32)got, (const char *)lbuf);
        }
        (void)agent_emit_str_data(c->out, str_make(lb.buf, lb.len));
        os_mem_free(out_buf);
        os_mem_free(lbuf);
        sb_fmt(c->out, "OK GET_LINES start=%lld end=%lld count=%lld\n", (i64)sl, (i64)el, (i64)cnt);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

/* ---- Atomic Multi-Span PATCH (PATCH_BEGIN / SPAN / SPAN_BYTES / PATCH_END) ---- */

static b32 agent_patch_push(AgentPatchBuf *p, i64 off0, i64 off1, Str payload) {
    if (!p || p->count >= NOTE_PATCH_MAX_SPANS) return 0;
    if (p->count >= p->cap) {
        i32 ncap = (p->cap > 0) ? (p->cap * NOTE_DIFF_GROW) : NOTE_PATCH_INIT_CAP;
        if (ncap > NOTE_PATCH_MAX_SPANS) ncap = NOTE_PATCH_MAX_SPANS;
        AgentPatchSpan *ns = (AgentPatchSpan *)os_mem_realloc(p->spans, (usize)ncap * sizeof(AgentPatchSpan));
        if (!ns) return 0;
        p->spans = ns;
        p->cap = ncap;
    }
    u8 *copy = 0;
    if (payload.len > 0) {
        copy = (u8 *)os_mem_alloc((usize)payload.len);
        if (!copy) return 0;
        mem_copy(copy, payload.data, (usize)payload.len);
    }
    p->spans[p->count].off0 = off0;
    p->spans[p->count].off1 = off1;
    p->spans[p->count].text = copy;
    p->spans[p->count].len = payload.len;
    p->count++;
    return 1;
}

static i32 agent_cmd_patch(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    AgentPatchBuf *p = c->patch;
    if (agent_is(cmd, "PATCH_BEGIN")) {
        if (!tab) return agent_err(c->out, "PATCH_BEGIN", "no active tab");
        if (!p || p->active) return agent_err(c->out, "PATCH_BEGIN", "patch already active");
        agent_patch_free(p);
        p->active = 1;
        p->tab_idx = c->target_tab;
        p->start_gen = tab->doc.edit_gen;
        sb_cstr(c->out, "OK PATCH_BEGIN\n");
        return 1;
    }
    if (agent_is(cmd, "SPAN")) {
        if (!p || !p->active) return agent_err(c->out, "SPAN", "no active patch; call PATCH_BEGIN first");
        if (!tab || c->target_tab != p->tab_idx) {
            p->failed = 1;
            return agent_err(c->out, "SPAN", "active tab changed during patch");
        }
        i64 line = 0;
        i64 col0 = 0;
        i64 col1 = 0;
        if (c->argc < NOTE_AGENT_ARG_FIVE || !str_parse_i64(c->argv[1], &line) ||
            !str_parse_i64(c->argv[2], &col0) || !str_parse_i64(c->argv[NOTE_AGENT_ARG_THREE], &col1)) {
            p->failed = 1;
            return agent_err(c->out, "SPAN", "invalid arguments");
        }
        i64 total = doc_total_lines(&tab->doc);
        if (line < 1 || line > total) {
            p->failed = 1;
            return agent_err(c->out, "SPAN", "line out of range");
        }
        i64 ls = 0;
        i64 le = 0;
        doc_line_bounds(&tab->doc, line - 1, &ls, &le, 0);
        i64 llen = le - ls;
        if (col0 < 0 || col1 < col0 || col1 > llen) {
            p->failed = 1;
            return agent_err(c->out, "SPAN", "column out of range");
        }
        i64 off0 = ls + col0;
        i64 off1 = ls + col1;
        if (!agent_patch_push(p, off0, off1, c->argv[NOTE_AGENT_ARG_FOUR])) {
            p->failed = 1;
            return agent_err(c->out, "SPAN", "patch span limit or out of memory");
        }
        sb_fmt(c->out, "OK SPAN idx=%d off0=%lld off1=%lld\n", p->count - 1, (i64)off0, (i64)off1);
        return 1;
    }
    if (agent_is(cmd, "SPAN_BYTES")) {
        if (!p || !p->active) return agent_err(c->out, "SPAN_BYTES", "no active patch; call PATCH_BEGIN first");
        if (!tab || c->target_tab != p->tab_idx) {
            p->failed = 1;
            return agent_err(c->out, "SPAN_BYTES", "active tab changed during patch");
        }
        i64 off0 = 0;
        i64 off1 = 0;
        if (c->argc < NOTE_AGENT_ARG_FOUR || !str_parse_i64(c->argv[1], &off0) ||
            !str_parse_i64(c->argv[2], &off1)) {
            p->failed = 1;
            return agent_err(c->out, "SPAN_BYTES", "invalid arguments");
        }
        if (!agent_patch_push(p, off0, off1, c->argv[NOTE_AGENT_ARG_THREE])) {
            p->failed = 1;
            return agent_err(c->out, "SPAN_BYTES", "patch span limit or out of memory");
        }
        sb_fmt(c->out, "OK SPAN_BYTES idx=%d off0=%lld off1=%lld\n", p->count - 1, (i64)off0, (i64)off1);
        return 1;
    }
    if (agent_is(cmd, "PATCH_END")) {
        if (!p || !p->active) return agent_err(c->out, "PATCH_END", "no active patch");
        if (p->failed) {
            agent_patch_free(p);
            return agent_err(c->out, "PATCH_END", "aborted due to invalid span");
        }
        if (!tab || c->target_tab != p->tab_idx || tab->doc.edit_gen != p->start_gen) {
            agent_patch_free(p);
            return agent_err(c->out, "PATCH_END", "document changed during patch");
        }
        for (i32 i = 0; i < p->count; ++i) {
            if (p->spans[i].off0 < 0 || p->spans[i].off0 > p->spans[i].off1 ||
                p->spans[i].off1 > tab->doc.total_bytes) {
                agent_patch_free(p);
                return agent_err(c->out, "PATCH_END", "span out of bounds");
            }
        }
        for (i32 i = 1; i < p->count; ++i) {
            AgentPatchSpan cur = p->spans[i];
            i32 j = i - 1;
            while (j >= 0 && (p->spans[j].off0 > cur.off0 ||
                              (p->spans[j].off0 == cur.off0 && p->spans[j].off1 > cur.off1))) {
                p->spans[j + 1] = p->spans[j];
                j--;
            }
            p->spans[j + 1] = cur;
        }
        for (i32 i = 1; i < p->count; ++i) {
            if (p->spans[i].off0 < p->spans[i - 1].off1) {
                agent_patch_free(p);
                return agent_err(c->out, "PATCH_END", "overlapping spans");
            }
        }
        i32 span_n = p->count;
        b32 edited = 0;
        if (span_n > 0) {
            note_undo_begin_group(&tab->doc);
            for (i32 i = span_n - 1; i >= 0; --i) {
                const AgentPatchSpan *sp = &p->spans[i];
                agent_set_sel(c->app, tab, sp->off0, sp->off1);
                if (sp->len > 0 || tab->doc.has_sel) {
                    if (doc_insert_text(&tab->doc, str_make(sp->text, sp->len), c->now, 0)) {
                        edited = 1;
                    }
                }
            }
            note_undo_end_group(&tab->doc);
        }
        agent_patch_free(p);
        if (edited) agent_mark_edited(c->app, tab, c->now);
        sb_fmt(c->out, "OK PATCH spans=%d gen=%llu bytes=%lld\n",
               span_n, (u64)tab->doc.edit_gen, (i64)tab->doc.total_bytes);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

static i32 agent_cmd_adv(AgentCtx *c, NoteTab *tab) {
    if (agent_is(c->argv[0], "HELP")) return agent_cmd_help(c);
    i32 res = agent_cmd_input(c);
    if (res == NOTE_AGENT_UNHANDLED) res = agent_cmd_diff_lines(c, tab);
    if (res == NOTE_AGENT_UNHANDLED) res = agent_cmd_patch(c, tab);
    return res;
}
