/*
 * Blood Bank Management System - DSA Project (C port of the Python/Flask app)
 *
 * Data structures / algorithms used:
 *   - Dynamic array ........ donor storage
 *   - Hash table (chaining)  blood-group index for O(1) average lookup
 *   - Bitmask compatibility  ABO/Rh donor-recipient rules (e.g. O- -> anyone)
 *   - qsort ................ ranking matches (exact group, same city, then name)
 *   - Min-heap (priority Q)  emergency request queue (urgency, then FIFO)
 *   - Graph (adj. matrix) .. BFS, DFS, Dijkstra shortest route
 *   - File persistence ..... data/donors.txt, data/requests.txt
 *
 * Shared core (data structures + algorithms), used by web.c and cli.c.
 */
#ifndef CORE_H
#define CORE_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>

#define NAME_LEN 50
#define CITY_LEN 30
#define GROUP_LEN 4
#define BUCKETS 16
#define MAXV 6
#define INF INT_MAX
#define DONOR_FILE "data/donors.txt"
#define REQ_FILE "data/requests.txt"

static const char *VALID_GROUPS[] = {"A+", "A-", "B+", "B-", "AB+", "AB-", "O+", "O-"};

typedef struct { int id; char name[NAME_LEN]; char group[GROUP_LEN]; char city[CITY_LEN]; } Donor;
typedef struct { int id; char patient[NAME_LEN]; char group[GROUP_LEN]; char city[CITY_LEN]; int urgency; } Request;

/* ---------- small helpers ---------- */
static void read_line(const char *prompt, char *buf, size_t n) {
    for (;;) {
        printf("%s", prompt);
        if (!fgets(buf, (int)n, stdin)) { buf[0] = 0; return; }
        buf[strcspn(buf, "\r\n")] = 0;
        for (char *p = buf; *p; p++) if (*p == '|') *p = ' ';   /* '|' is our file delimiter */
        if (buf[0]) return;
        printf("  Input cannot be empty.\n");
    }
}
static int read_int(const char *prompt, int lo, int hi) {
    char b[32];
    for (;;) {
        printf("%s", prompt);
        if (!fgets(b, sizeof b, stdin)) return lo;
        char *e; long v = strtol(b, &e, 10);
        if (e != b && (*e == '\n' || *e == 0) && v >= lo && v <= hi) return (int)v;
        printf("  Enter a number between %d and %d.\n", lo, hi);
    }
}
static void upper(char *s) { for (; *s; s++) *s = (char)toupper((unsigned char)*s); }
static int valid_group(const char *g) {
    for (int i = 0; i < 8; i++) if (!strcmp(g, VALID_GROUPS[i])) return 1;
    return 0;
}
static void read_group(char *out) {
    for (;;) {
        read_line("  Blood group (A+ A- B+ B- AB+ AB- O+ O-): ", out, GROUP_LEN);
        upper(out);
        if (valid_group(out)) return;
        printf("  Invalid blood group.\n");
    }
}
static int ci_cmp(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        int d = tolower((unsigned char)*a) - tolower((unsigned char)*b);
        if (d) return d;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}
static void *xrealloc(void *p, size_t n) {
    p = realloc(p, n);
    if (!p) { fprintf(stderr, "Out of memory\n"); exit(1); }
    return p;
}

/* ---------- storage: donors (dynamic array) + requests (min-heap) ---------- */
static Donor *donors; static int ndonors, cap_donors, next_donor_id = 1;
static Request *heap; static int nreq, cap_req, next_req_id = 1;

/* ---------- hash table: blood group -> linked list of donor indices ---------- */
typedef struct HNode { int idx; struct HNode *next; } HNode;
static HNode *table[BUCKETS];

static unsigned hash_str(const char *s) {            /* djb2 */
    unsigned h = 5381;
    while (*s) h = h * 33 + (unsigned char)*s++;
    return h % BUCKETS;
}
static void hash_clear(void) {
    for (int i = 0; i < BUCKETS; i++) {
        for (HNode *n = table[i]; n;) { HNode *t = n->next; free(n); n = t; }
        table[i] = NULL;
    }
}
static void hash_insert(int idx) {
    unsigned b = hash_str(donors[idx].group);
    HNode *n = xrealloc(NULL, sizeof *n);
    n->idx = idx; n->next = table[b]; table[b] = n;
}
static void hash_rebuild(void) {
    hash_clear();
    for (int i = 0; i < ndonors; i++) hash_insert(i);
}

/* ---------- min-heap priority queue (urgency 1 = most critical, ties by id) ---------- */
static int req_less(const Request *a, const Request *b) {
    return a->urgency != b->urgency ? a->urgency < b->urgency : a->id < b->id;
}
static void heap_push(Request r) {
    if (nreq == cap_req) { cap_req = cap_req ? cap_req * 2 : 8; heap = xrealloc(heap, cap_req * sizeof *heap); }
    int i = nreq++;
    heap[i] = r;
    while (i > 0 && req_less(&heap[i], &heap[(i - 1) / 2])) {
        Request t = heap[i]; heap[i] = heap[(i - 1) / 2]; heap[(i - 1) / 2] = t;
        i = (i - 1) / 2;
    }
}
static int heap_pop(Request *out) {
    if (!nreq) return 0;
    *out = heap[0];
    heap[0] = heap[--nreq];
    int i = 0;
    for (;;) {
        int l = 2 * i + 1, r = l + 1, m = i;
        if (l < nreq && req_less(&heap[l], &heap[m])) m = l;
        if (r < nreq && req_less(&heap[r], &heap[m])) m = r;
        if (m == i) break;
        Request t = heap[i]; heap[i] = heap[m]; heap[m] = t;
        i = m;
    }
    return 1;
}

/* ---------- persistence ---------- */
static void save_all(void) {
    FILE *f = fopen(DONOR_FILE, "w");
    if (f) {
        for (int i = 0; i < ndonors; i++)
            fprintf(f, "%d|%s|%s|%s\n", donors[i].id, donors[i].name, donors[i].group, donors[i].city);
        fclose(f);
    }
    else perror("save donors");
    f = fopen(REQ_FILE, "w");
    if (f) {
        for (int i = 0; i < nreq; i++)
            fprintf(f, "%d|%s|%s|%s|%d\n", heap[i].id, heap[i].patient, heap[i].group, heap[i].city, heap[i].urgency);
        fclose(f);
    }
    else perror("save requests");
}
static void add_donor_rec(Donor d) {
    if (ndonors == cap_donors) { cap_donors = cap_donors ? cap_donors * 2 : 16; donors = xrealloc(donors, cap_donors * sizeof *donors); }
    donors[ndonors++] = d;
}
static void load_all(void) {
    char line[256];
    FILE *f = fopen(DONOR_FILE, "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            Donor d; line[strcspn(line, "\r\n")] = 0;
            char *id = strtok(line, "|"), *nm = strtok(NULL, "|"), *g = strtok(NULL, "|"), *c = strtok(NULL, "|");
            if (!id || !nm || !g || !c) continue;
            d.id = atoi(id);
            snprintf(d.name, NAME_LEN, "%s", nm); snprintf(d.group, GROUP_LEN, "%s", g); snprintf(d.city, CITY_LEN, "%s", c);
            add_donor_rec(d);
            if (d.id >= next_donor_id) next_donor_id = d.id + 1;
        }
        fclose(f);
    }
    f = fopen(REQ_FILE, "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            Request r; line[strcspn(line, "\r\n")] = 0;
            char *id = strtok(line, "|"), *p = strtok(NULL, "|"), *g = strtok(NULL, "|"),
                 *c = strtok(NULL, "|"), *u = strtok(NULL, "|");
            if (!id || !p || !g || !c || !u) continue;
            r.id = atoi(id); r.urgency = atoi(u);
            snprintf(r.patient, NAME_LEN, "%s", p); snprintf(r.group, GROUP_LEN, "%s", g); snprintf(r.city, CITY_LEN, "%s", c);
            heap_push(r);
            if (r.id >= next_req_id) next_req_id = r.id + 1;
        }
        fclose(f);
    }
    if (ndonors == 0) {                              /* same seed data as the original app */
        const char *seed[][3] = {{"Aarav Demo","O+","Pune"},{"Mira Sample","A+","Pune"},
                                 {"Rohan Demo","O+","Mumbai"},{"Anaya Sample","O-","Pune"}};
        for (int i = 0; i < 4; i++) {
            Donor d = {next_donor_id++, "", "", ""};
            snprintf(d.name, NAME_LEN, "%s", seed[i][0]); snprintf(d.group, GROUP_LEN, "%s", seed[i][1]); snprintf(d.city, CITY_LEN, "%s", seed[i][2]);
            add_donor_rec(d);
        }
    }
    hash_rebuild();
    save_all();
}

/* ---------- matching ---------- */
/* Blood type as bitmask: A=1, B=2, Rh+=4. A donor can give to a recipient
 * iff every antigen the donor has is also present in the recipient. */
static int antigens(const char *g) {
    int m = 0;
    if (strchr(g, 'A')) m |= 1;
    if (strchr(g, 'B')) m |= 2;
    if (strchr(g, '+')) m |= 4;
    return m;
}
static int compatible(const char *donor, const char *recipient) {
    return (antigens(donor) & ~antigens(recipient)) == 0;
}
static const char *match_city, *match_group;
static int match_cmp(const void *a, const void *b) {   /* exact group, then same city, then name */
    const Donor *x = &donors[*(const int *)a], *y = &donors[*(const int *)b];
    int ex = strcmp(x->group, match_group) != 0, ey = strcmp(y->group, match_group) != 0;
    if (ex != ey) return ex - ey;
    int cx = ci_cmp(x->city, match_city) != 0, cy = ci_cmp(y->city, match_city) != 0;
    return cx != cy ? cx - cy : ci_cmp(x->name, y->name);
}
static int find_matches(const char *group, const char *city, int **out) {
    int cnt = 0, *arr = NULL;
    for (int g = 0; g < 8; g++) {                      /* hash lookup per compatible donor group */
        if (!compatible(VALID_GROUPS[g], group)) continue;
        for (HNode *n = table[hash_str(VALID_GROUPS[g])]; n; n = n->next)
            if (!strcmp(donors[n->idx].group, VALID_GROUPS[g])) {
                arr = xrealloc(arr, (cnt + 1) * sizeof *arr); arr[cnt++] = n->idx;
            }
    }
    match_city = city; match_group = group;
    if (cnt > 1) qsort(arr, cnt, sizeof *arr, match_cmp);
    *out = arr;
    return cnt;
}
static void print_matches(const char *group, const char *city) {
    int *m, n = find_matches(group, city, &m);
    printf("\nCompatible donors for %s (exact group first, then same city %s): %d found\n", group, city, n);
    for (int i = 0; i < n; i++) {
        const Donor *d = &donors[m[i]];
        printf("  #%-3d %-20s %-4s %-12s%s%s\n", d->id, d->name, d->group, d->city,
               strcmp(d->group, group) == 0 ? " [exact]" : " [compatible]",
               ci_cmp(d->city, city) == 0 ? " same city" : "");
    }
    free(m);
}

/* ---------- graph: demo road network (returns results as arrays) ---------- */
static const char *VNAME[MAXV] = {"Hospital", "Central", "East", "BloodBank", "North", "West"};
static int G[MAXV][MAXV];
static void graph_init(void) {
    memset(G, 0, sizeof G);
    int e[][3] = {{0,1,2},{0,2,5},{1,3,3},{2,3,2},{0,4,4},{4,3,6},{1,5,3},{5,3,4}};
    for (unsigned i = 0; i < sizeof e / sizeof e[0]; i++) G[e[i][0]][e[i][1]] = G[e[i][1]][e[i][0]] = e[i][2];
}
static int bfs_order(int s, int *out) {              /* the output array doubles as the queue */
    int h = 0, t = 0, vis[MAXV] = {0};
    out[t++] = s; vis[s] = 1;
    while (h < t) {
        int u = out[h++];
        for (int v = 0; v < MAXV; v++) if (G[u][v] && !vis[v]) { vis[v] = 1; out[t++] = v; }
    }
    return t;
}
static int dfs_order(int s, int *out) {
    int st[MAXV * MAXV], top = 0, n = 0, vis[MAXV] = {0};
    st[top++] = s;
    while (top) {
        int u = st[--top];
        if (vis[u]) continue;
        vis[u] = 1; out[n++] = u;
        for (int v = MAXV - 1; v >= 0; v--) if (G[u][v] && !vis[v]) st[top++] = v;
    }
    return n;
}
/* Dijkstra: fills path (forward order), returns its length, 0 if unreachable */
static int shortest_path(int s, int e, int *path, int *total) {
    int dist[MAXV], prev[MAXV], done[MAXV] = {0};
    for (int i = 0; i < MAXV; i++) { dist[i] = INF; prev[i] = -1; }
    dist[s] = 0;
    for (int k = 0; k < MAXV; k++) {
        int u = -1;
        for (int i = 0; i < MAXV; i++) if (!done[i] && dist[i] != INF && (u < 0 || dist[i] < dist[u])) u = i;
        if (u < 0) break;
        done[u] = 1;
        for (int v = 0; v < MAXV; v++)
            if (G[u][v] && dist[u] + G[u][v] < dist[v]) { dist[v] = dist[u] + G[u][v]; prev[v] = u; }
    }
    if (dist[e] == INF) return 0;
    int tmp[MAXV], n = 0;
    for (int v = e; v != -1; v = prev[v]) tmp[n++] = v;
    for (int i = 0; i < n; i++) path[i] = tmp[n - 1 - i];
    *total = dist[e];
    return n;
}

/* ---------- misc shared ---------- */
static int req_cmp(const void *a, const void *b) {
    const Request *x = a, *y = b;
    return req_less(x, y) ? -1 : (req_less(y, x) ? 1 : 0);
}
static Request *requests_sorted(int *n) {            /* non-destructive snapshot, most urgent first */
    Request *c = xrealloc(NULL, (nreq ? nreq : 1) * sizeof *c);
    memcpy(c, heap, nreq * sizeof *c);
    qsort(c, nreq, sizeof *c, req_cmp);
    *n = nreq;
    return c;
}
static int group_count(const char *g) {             /* hash-table lookup */
    int c = 0;
    for (HNode *n = table[hash_str(g)]; n; n = n->next) if (!strcmp(donors[n->idx].group, g)) c++;
    return c;
}
static void core_init(void) {
#ifdef _WIN32
    if (system("if not exist data mkdir data")) {}
#else
    if (system("mkdir -p data")) {}
#endif
    graph_init();
    load_all();
}
#endif /* CORE_H */
