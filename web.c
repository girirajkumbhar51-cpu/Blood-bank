/*
 * Web front-end (HTTP server written in C) - replaces the Flask app.
 * Routes: /  /donors  /donors/delete  /requests  /requests/serve  /matching  /route
 * Listens on 127.0.0.1 only. Usage: ./bloodbank [port]   (default 5000)
 */
#include "core.h"
#include <stdarg.h>
#include <stdint.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define CLOSESOCK closesocket
static CRITICAL_SECTION lock;
#define LOCK() EnterCriticalSection(&lock)
#define UNLOCK() LeaveCriticalSection(&lock)
#else
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
typedef int sock_t;
#define CLOSESOCK close
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&lock)
#define UNLOCK() pthread_mutex_unlock(&lock)
#endif

static const char *CSS =
"body{font-family:Arial,sans-serif;margin:0;background:#f4f6fb;color:#202638}"
"header{background:#7d1832;color:white;padding:22px}header h1{margin:0 0 10px;font-size:22px}"
"nav a{color:white;margin-right:18px}main{max-width:900px;margin:30px auto;background:white;padding:28px;border-radius:12px}"
"input,select,button{padding:10px;margin:6px;border:1px solid #bbb;border-radius:6px}"
"button{background:#7d1832;color:white;cursor:pointer}button.small{padding:4px 10px;margin:0}"
".cards{display:flex;gap:16px;flex-wrap:wrap}.card{background:#fcecf0;padding:18px;border-radius:10px;min-width:150px}"
".card p{font-size:28px;margin:6px 0 0}table{width:100%;border-collapse:collapse;margin-top:10px}"
"th,td{text-align:left;padding:8px;border-bottom:1px solid #eee}th{background:#fcecf0}"
".err{color:#7d1832;font-weight:bold}.tag{background:#fcecf0;border-radius:6px;padding:2px 8px;font-size:13px}"
".crit{background:#7d1832;color:#fff}form.inline{display:inline}footer{text-align:center;padding:20px;color:#666}";

/* ---------- growable string buffer ---------- */
typedef struct { char *d; size_t n, cap; } Buf;
static void bputn(Buf *b, const char *s, size_t l) {
    if (b->n + l + 1 > b->cap) { b->cap = (b->n + l + 1) * 2; b->d = xrealloc(b->d, b->cap); }
    memcpy(b->d + b->n, s, l); b->n += l; b->d[b->n] = 0;
}
static void bputs(Buf *b, const char *s) { bputn(b, s, strlen(s)); }
static void bprintf(Buf *b, const char *fmt, ...) {
    char tmp[1024]; va_list ap;
    va_start(ap, fmt); vsnprintf(tmp, sizeof tmp, fmt, ap); va_end(ap);
    bputs(b, tmp);
}
static void besc(Buf *b, const char *s) {           /* HTML-escape user data (prevents XSS) */
    for (; *s; s++) {
        switch (*s) {
            case '&': bputs(b, "&amp;"); break;  case '<': bputs(b, "&lt;"); break;
            case '>': bputs(b, "&gt;"); break;   case '"': bputs(b, "&quot;"); break;
            case '\'': bputs(b, "&#39;"); break; default: bputn(b, s, 1);
        }
    }
}

/* ---------- request parsing ---------- */
static int form_get(const char *s, const char *key, char *out, size_t n) {
    size_t kl = strlen(key);
    while (*s) {
        if (!strncmp(s, key, kl) && s[kl] == '=') {
            size_t i = 0; s += kl + 1;
            while (*s && *s != '&') {
                char c = *s;
                if (c == '+') c = ' ';
                else if (c == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2])) {
                    char h[3] = {s[1], s[2], 0}; c = (char)strtol(h, NULL, 16); s += 2;
                }
                if (i + 1 < n) out[i++] = c;
                s++;
            }
            out[i] = 0; return 1;
        }
        while (*s && *s != '&') s++;
        if (*s == '&') s++;
    }
    out[0] = 0; return 0;
}
static void clean(char *s) {                        /* strip control chars and '|', trim spaces */
    for (char *p = s; *p; p++) if ((unsigned char)*p < 32 || *p == '|') *p = ' ';
    char *a = s; while (*a == ' ') a++;
    memmove(s, a, strlen(a) + 1);
    for (size_t l = strlen(s); l && s[l - 1] == ' '; l--) s[l - 1] = 0;
}
static int get_group(const char *data, char *out) {  /* returns 1 if valid */
    form_get(data, "blood_group", out, GROUP_LEN); clean(out); upper(out);
    return valid_group(out);
}
static int vidx(const char *data, const char *key, int def) {
    char v[CITY_LEN];
    form_get(data, key, v, sizeof v);
    for (int i = 0; i < MAXV; i++) if (!ci_cmp(v, VNAME[i])) return i;
    return def;
}

/* ---------- HTTP responses ---------- */
static void respond(Buf *out, const char *status, const char *type, const char *extra, const char *body, size_t len) {
    bprintf(out, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nConnection: close\r\n"
                 "X-Content-Type-Options: nosniff\r\n%s\r\n", status, type, (unsigned long)len, extra ? extra : "");
    bputn(out, body, len);
}
static void redirect(Buf *out, const char *to) {
    char h[128]; snprintf(h, sizeof h, "Location: %s\r\n", to);
    respond(out, "303 See Other", "text/plain", h, "", 0);
}

/* ---------- HTML pages ---------- */
static void page_begin(Buf *b, const char *title) {
    bputs(b, "<!doctype html><html><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
             "<title>Smart Blood Bank</title><link rel=\"stylesheet\" href=\"/static/style.css\"></head><body>"
             "<header><h1>Smart Blood Bank &amp; Donor Matching Network</h1><nav>"
             "<a href=\"/\">Dashboard</a><a href=\"/donors\">Donors</a><a href=\"/requests\">Requests</a>"
             "<a href=\"/matching\">Matching</a><a href=\"/route\">Route Demo</a></nav></header><main>");
    bprintf(b, "<h2>%s</h2>", title);
}
static void page_end(Buf *b) {
    bputs(b, "</main><footer>Educational prototype &bull; Synthetic demo data only &bull; Powered by C</footer></body></html>");
}
static void page_error(Buf *b, const char *msg) {
    page_begin(b, "Something went wrong");
    bputs(b, "<p class=\"err\">"); besc(b, msg);
    bputs(b, "</p><p><a href=\"javascript:history.back()\">&larr; Go back</a></p>");
    page_end(b);
}
static void group_select(Buf *b, const char *name, const char *sel) {
    bprintf(b, "<select name=\"%s\">", name);
    for (int i = 0; i < 8; i++) bprintf(b, "<option%s>%s</option>", !strcmp(sel, VALID_GROUPS[i]) ? " selected" : "", VALID_GROUPS[i]);
    bputs(b, "</select>");
}
static void vertex_select(Buf *b, const char *name, int sel) {
    bprintf(b, "<select name=\"%s\">", name);
    for (int i = 0; i < MAXV; i++) bprintf(b, "<option%s>%s</option>", i == sel ? " selected" : "", VNAME[i]);
    bputs(b, "</select>");
}
static void render_matches(Buf *b, const char *group, const char *city) {
    int *m, n = find_matches(group, city, &m);
    bprintf(b, "<p>Recipient group: <b>%s</b> | Preferred city: <b>", group); besc(b, city);
    bprintf(b, "</b> | %d compatible donor(s)</p>", n);
    if (!n) { bputs(b, "<p>No compatible donor records.</p>"); free(m); return; }
    bputs(b, "<table><tr><th>Name</th><th>Group</th><th>City</th><th>Match</th></tr>");
    for (int i = 0; i < n; i++) {
        const Donor *d = &donors[m[i]];
        bputs(b, "<tr><td>"); besc(b, d->name);
        bprintf(b, "</td><td>%s</td><td>", d->group); besc(b, d->city);
        bprintf(b, "</td><td><span class=\"tag\">%s</span>%s</td></tr>", !strcmp(d->group, group) ? "exact" : "compatible",
                ci_cmp(d->city, city) == 0 ? " <span class=\"tag\">same city</span>" : "");
    }
    bputs(b, "</table>");
    free(m);
}
static const char *URG[] = {"", "Critical", "High", "Normal"};

static void page_dashboard(Buf *b) {
    page_begin(b, "Dashboard");
    bprintf(b, "<div class=\"cards\"><div class=\"card\"><h3>Donor records</h3><p>%d</p></div>"
               "<div class=\"card\"><h3>Pending requests</h3><p>%d</p></div></div>", ndonors, nreq);
    bputs(b, "<h3>Stock by blood group (hash table)</h3><table><tr>");
    for (int i = 0; i < 8; i++) bprintf(b, "<th>%s</th>", VALID_GROUPS[i]);
    bputs(b, "</tr><tr>");
    for (int i = 0; i < 8; i++) bprintf(b, "<td>%d</td>", group_count(VALID_GROUPS[i]));
    bputs(b, "</tr></table><p>Use the navigation links to manage records, match donors and test the route demo.</p>");
    page_end(b);
}
static void page_donors(Buf *b) {
    page_begin(b, "Register a Demo Donor");
    bputs(b, "<form method=\"post\" action=\"/donors\"><input name=\"name\" placeholder=\"Demo name\" maxlength=\"49\" required>");
    group_select(b, "blood_group", "");
    bputs(b, "<input name=\"city\" placeholder=\"City\" maxlength=\"29\" required><button>Add donor</button></form>"
             "<h3>Donor records</h3><table><tr><th>ID</th><th>Name</th><th>Group</th><th>City</th><th></th></tr>");
    for (int i = 0; i < ndonors; i++) {
        bprintf(b, "<tr><td>%d</td><td>", donors[i].id); besc(b, donors[i].name);
        bprintf(b, "</td><td>%s</td><td>", donors[i].group); besc(b, donors[i].city);
        bprintf(b, "</td><td><form class=\"inline\" method=\"post\" action=\"/donors/delete\">"
                   "<input type=\"hidden\" name=\"id\" value=\"%d\"><button class=\"small\">Delete</button></form></td></tr>", donors[i].id);
    }
    bputs(b, "</table>");
    page_end(b);
}
static void page_requests(Buf *b) {
    page_begin(b, "Blood Requests");
    bputs(b, "<form method=\"post\" action=\"/requests\"><input name=\"patient\" placeholder=\"Patient name\" maxlength=\"49\" required>");
    group_select(b, "blood_group", "");
    bputs(b, "<input name=\"city\" placeholder=\"City\" maxlength=\"29\" required>"
             "<select name=\"urgency\"><option value=\"1\">Critical</option><option value=\"2\">High</option>"
             "<option value=\"3\" selected>Normal</option></select><button>Add request</button></form>"
             "<h3>Pending queue (min-heap, most urgent first)</h3>");
    int n; Request *r = requests_sorted(&n);
    if (!n) bputs(b, "<p>No pending requests.</p>");
    else {
        bputs(b, "<table><tr><th>ID</th><th>Patient</th><th>Group</th><th>City</th><th>Urgency</th></tr>");
        for (int i = 0; i < n; i++) {
            bprintf(b, "<tr><td>%d</td><td>", r[i].id); besc(b, r[i].patient);
            bprintf(b, "</td><td>%s</td><td>", r[i].group); besc(b, r[i].city);
            bprintf(b, "</td><td><span class=\"tag%s\">%s</span></td></tr>", r[i].urgency == 1 ? " crit" : "", URG[r[i].urgency]);
        }
        bputs(b, "</table><form method=\"post\" action=\"/requests/serve\"><button>Serve next request &rarr;</button></form>");
    }
    free(r);
    page_end(b);
}
static void page_serve(Buf *b) {
    Request r;
    page_begin(b, "Serve Next Request");
    if (!heap_pop(&r)) { bputs(b, "<p>No pending requests.</p>"); page_end(b); return; }
    save_all();
    bputs(b, "<p>Serving request #"); bprintf(b, "%d: <b>", r.id); besc(b, r.patient);
    bprintf(b, "</b> needs <b>%s</b> in ", r.group); besc(b, r.city);
    bprintf(b, " (%s)</p>", URG[r.urgency]);
    render_matches(b, r.group, r.city);
    bputs(b, "<p><a href=\"/requests\">&larr; Back to requests</a></p>");
    page_end(b);
}
static void page_matching(Buf *b, const char *q) {
    char g[GROUP_LEN], c[CITY_LEN];
    if (!get_group(q, g)) strcpy(g, "O+");
    form_get(q, "city", c, sizeof c); clean(c);
    if (!c[0]) strcpy(c, "Pune");
    page_begin(b, "Donor Matching");
    bputs(b, "<form method=\"get\" action=\"/matching\">"); group_select(b, "blood_group", g);
    bputs(b, "<input name=\"city\" value=\""); besc(b, c);
    bputs(b, "\" placeholder=\"City\" maxlength=\"29\"><button>Find donors</button></form>");
    render_matches(b, g, c);
    page_end(b);
}
static void page_route(Buf *b, const char *q) {
    int s = vidx(q, "from", 0), e = vidx(q, "to", 3), order[MAXV], path[MAXV], n, total = 0;
    page_begin(b, "Shortest Route Demonstration");
    bputs(b, "<form method=\"get\" action=\"/route\">From "); vertex_select(b, "from", s);
    bputs(b, " To "); vertex_select(b, "to", e); bputs(b, "<button>Find route</button></form>");
    n = shortest_path(s, e, path, &total);
    if (!n) bputs(b, "<p>No route found.</p>");
    else {
        bputs(b, "<p><b>Dijkstra shortest path:</b> ");
        for (int i = 0; i < n; i++) bprintf(b, "%s%s", i ? " &rarr; " : "", VNAME[path[i]]);
        bprintf(b, "</p><p>Illustrative distance: %d units</p>", total);
    }
    n = bfs_order(s, order);
    bprintf(b, "<p><b>BFS from %s:</b> ", VNAME[s]);
    for (int i = 0; i < n; i++) bprintf(b, "%s%s", i ? " &rarr; " : "", VNAME[order[i]]);
    n = dfs_order(s, order);
    bprintf(b, "</p><p><b>DFS from %s:</b> ", VNAME[s]);
    for (int i = 0; i < n; i++) bprintf(b, "%s%s", i ? " &rarr; " : "", VNAME[order[i]]);
    bputs(b, "</p><p><small>Fictional demonstration graph; distances are illustrative only.</small></p>");
    page_end(b);
}

/* ---------- POST handlers (return error message or NULL) ---------- */
static const char *post_donor(const char *body) {
    Donor d; d.id = 0;
    form_get(body, "name", d.name, NAME_LEN); clean(d.name);
    form_get(body, "city", d.city, CITY_LEN); clean(d.city);
    if (!get_group(body, d.group)) return "Invalid blood group.";
    if (!d.name[0] || !d.city[0]) return "Name and city are required.";
    d.id = next_donor_id++;
    add_donor_rec(d); hash_rebuild(); save_all();
    return NULL;
}
static const char *post_request(const char *body) {
    Request r; char u[8];
    form_get(body, "patient", r.patient, NAME_LEN); clean(r.patient);
    form_get(body, "city", r.city, CITY_LEN); clean(r.city);
    form_get(body, "urgency", u, sizeof u); r.urgency = atoi(u);
    if (!get_group(body, r.group)) return "Invalid blood group.";
    if (!r.patient[0] || !r.city[0]) return "Patient and city are required.";
    if (r.urgency < 1 || r.urgency > 3) return "Invalid urgency.";
    r.id = next_req_id++;
    heap_push(r); save_all();
    return NULL;
}
static const char *post_delete(const char *body) {
    char v[16]; form_get(body, "id", v, sizeof v);
    int id = atoi(v);
    for (int i = 0; i < ndonors; i++) if (donors[i].id == id) {
        memmove(&donors[i], &donors[i + 1], (ndonors - i - 1) * sizeof *donors);
        ndonors--; hash_rebuild(); save_all();
        return NULL;
    }
    return "No donor with that ID.";
}

/* ---------- router ---------- */
static void route(const char *method, const char *path, const char *query, const char *body, Buf *out) {
    Buf pg = {0}; int status = 200, post = !strcmp(method, "POST");
    const char *err = NULL, *redir = NULL;
    if (!strcmp(path, "/static/style.css")) { respond(out, "200 OK", "text/css", NULL, CSS, strlen(CSS)); return; }
    else if (!strcmp(path, "/")) page_dashboard(&pg);
    else if (!strcmp(path, "/donors")) { if (post) { err = post_donor(body); redir = "/donors"; } else page_donors(&pg); }
    else if (!strcmp(path, "/donors/delete") && post) { err = post_delete(body); redir = "/donors"; }
    else if (!strcmp(path, "/requests")) { if (post) { err = post_request(body); redir = "/requests"; } else page_requests(&pg); }
    else if (!strcmp(path, "/requests/serve") && post) page_serve(&pg);
    else if (!strcmp(path, "/matching")) page_matching(&pg, query);
    else if (!strcmp(path, "/route")) page_route(&pg, query);
    else { status = 404; page_error(&pg, "Page not found."); }
    if (err) { status = 400; free(pg.d); memset(&pg, 0, sizeof pg); page_error(&pg, err); }
    else if (redir) { redirect(out, redir); free(pg.d); return; }
    respond(out, status == 200 ? "200 OK" : status == 400 ? "400 Bad Request" : "404 Not Found",
            "text/html; charset=utf-8", NULL, pg.d ? pg.d : "", pg.n);
    free(pg.d);
}

/* ---------- connection handling (one thread per connection, data guarded by a mutex) ---------- */
static void handle_conn(sock_t c) {
    char req[16384]; int len = 0;
#ifdef _WIN32
    DWORD tv = 5000; setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv);
#else
    struct timeval tv = {5, 0}; setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
#endif
    while (len < (int)sizeof req - 1) {
        int n = (int)recv(c, req + len, sizeof req - 1 - len, 0);
        if (n <= 0) break;
        len += n; req[len] = 0;
        char *he = strstr(req, "\r\n\r\n");
        if (he) {
            int cl = 0; char *p = strstr(req, "Content-Length:");
            if (!p) p = strstr(req, "content-length:");
            if (p) cl = atoi(p + 15);
            if (len >= (he - req) + 4 + cl) break;
        }
    }
    char method[8], target[512];
    char *he = strstr(req, "\r\n\r\n");
    if (!he || sscanf(req, "%7s %511s", method, target) != 2) { CLOSESOCK(c); return; }
    char *query = strchr(target, '?');
    if (query) *query++ = 0; else query = target + strlen(target);
    Buf out = {0};
    LOCK(); route(method, target, query, he + 4, &out); UNLOCK();
    for (size_t sent = 0; sent < out.n;) {
        int n = (int)send(c, out.d + sent, (int)(out.n - sent), 0);
        if (n <= 0) break;
        sent += (size_t)n;
    }
    free(out.d);
    CLOSESOCK(c);
}
#ifdef _WIN32
static DWORD WINAPI worker(LPVOID p) { handle_conn((sock_t)(intptr_t)p); return 0; }
#else
static void *worker(void *p) { handle_conn((sock_t)(intptr_t)p); return NULL; }
#endif

int main(int argc, char **argv) {
    int port = argc > 1 ? atoi(argv[1]) : 5000;
    if (port < 1 || port > 65535) port = 5000;
#ifdef _WIN32
    WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa); InitializeCriticalSection(&lock);
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    core_init();
    sock_t srv = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1; setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(srv, (struct sockaddr *)&a, sizeof a) < 0 || listen(srv, 32) < 0) {
        fprintf(stderr, "Cannot listen on port %d (is it already in use? try: ./bloodbank 8080)\n", port);
        return 1;
    }
    printf("Smart Blood Bank running at http://127.0.0.1:%d  (Ctrl+C to stop)\n", port);
    for (;;) {
        sock_t c = accept(srv, NULL, NULL);
        if (c < 0) continue;
#ifdef _WIN32
        HANDLE h = CreateThread(NULL, 0, worker, (LPVOID)(intptr_t)c, 0, NULL);
        if (h) CloseHandle(h); else CLOSESOCK(c);
#else
        pthread_t t;
        if (pthread_create(&t, NULL, worker, (void *)(intptr_t)c) == 0) pthread_detach(t); else CLOSESOCK(c);
#endif
    }
}
