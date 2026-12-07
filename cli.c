/* Console front-end for the Blood Bank core. */
#include "core.h"

static int pick_vertex(const char *prompt) {
    for (int i = 0; i < MAXV; i++) printf("  %d) %s\n", i + 1, VNAME[i]);
    return read_int(prompt, 1, MAXV) - 1;
}
/* ---------- menu actions ---------- */
static void list_donors(void) {
    printf("\n%-5s %-20s %-6s %s\n", "ID", "Name", "Group", "City");
    for (int i = 0; i < ndonors; i++) printf("%-5d %-20s %-6s %s\n", donors[i].id, donors[i].name, donors[i].group, donors[i].city);
    printf("Total donors: %d\n", ndonors);
}
static void add_donor(void) {
    Donor d; d.id = next_donor_id++;
    read_line("  Donor name: ", d.name, NAME_LEN);
    read_group(d.group);
    read_line("  City: ", d.city, CITY_LEN);
    add_donor_rec(d); hash_rebuild(); save_all();
    printf("Donor #%d added.\n", d.id);
}
static void delete_donor(void) {
    int id = read_int("  Donor ID to delete: ", 1, INT_MAX);
    for (int i = 0; i < ndonors; i++) if (donors[i].id == id) {
        memmove(&donors[i], &donors[i + 1], (ndonors - i - 1) * sizeof *donors);
        ndonors--; hash_rebuild(); save_all();
        printf("Donor deleted.\n"); return;
    }
    printf("No donor with that ID.\n");
}
static void list_requests(void) {
    Request *c = xrealloc(NULL, (nreq ? nreq : 1) * sizeof *c);
    int n = nreq; memcpy(c, heap, n * sizeof *c);
    Request *orig = heap; int on = nreq, oc = cap_req;     /* non-destructive: pop from a copy */
    heap = c; cap_req = n;
    printf("\nPending requests (most urgent first):\n");
    Request r; int k = 0;
    static const char *U[] = {"", "CRITICAL", "HIGH", "NORMAL"};
    while (heap_pop(&r)) { printf("  #%-3d %-20s %-4s %-12s %s\n", r.id, r.patient, r.group, r.city, U[r.urgency]); k++; }
    if (!k) printf("  (none)\n");
    free(c); heap = orig; nreq = on; cap_req = oc;
}
static void add_request(void) {
    Request r; r.id = next_req_id++;
    read_line("  Patient name: ", r.patient, NAME_LEN);
    read_group(r.group);
    read_line("  City: ", r.city, CITY_LEN);
    r.urgency = read_int("  Urgency (1=Critical 2=High 3=Normal): ", 1, 3);
    heap_push(r); save_all();
    printf("Request #%d queued.\n", r.id);
}
static void serve_request(void) {
    Request r;
    if (!heap_pop(&r)) { printf("No pending requests.\n"); return; }
    printf("\nServing request #%d: %s needs %s in %s (urgency %d)\n", r.id, r.patient, r.group, r.city, r.urgency);
    print_matches(r.group, r.city);
    save_all();
}
static void matching(void) {
    char g[GROUP_LEN], c[CITY_LEN];
    read_group(g); read_line("  City: ", c, CITY_LEN);
    print_matches(g, c);
}
static void route_menu(void) {
    printf("\n1) Shortest path (Dijkstra)  2) BFS traversal  3) DFS traversal\n");
    int ch = read_int("Choice: ", 1, 3), order[MAXV], path[MAXV], n, total;
    if (ch == 1) {
        printf("From:\n"); int s = pick_vertex("  > "); printf("To:\n"); int e = pick_vertex("  > ");
        n = shortest_path(s, e, path, &total);
        if (!n) { printf("No route found.\n"); return; }
        printf("Shortest route: ");
        for (int i = 0; i < n; i++) printf("%s%s", i ? " -> " : "", VNAME[path[i]]);
        printf("\nTotal distance: %d km (illustrative)\n", total);
    } else {
        printf("Start:\n"); int s = pick_vertex("  > ");
        n = ch == 2 ? bfs_order(s, order) : dfs_order(s, order);
        for (int i = 0; i < n; i++) printf("%s%s", i ? " -> " : "", VNAME[order[i]]);
        printf("\n");
    }
}

int main(void) {
    core_init();
    for (;;) {
        printf("\n===== BLOOD BANK SYSTEM (CLI) =====\n"
               " 1. List donors        2. Add donor        3. Delete donor\n"
               " 4. List requests      5. Add request      6. Serve next request\n"
               " 7. Find matching donors\n"
               " 8. Route / graph demo\n"
               " 0. Exit\n");
        switch (read_int("Choice: ", 0, 8)) {
            case 1: list_donors(); break;   case 2: add_donor(); break;
            case 3: delete_donor(); break;  case 4: list_requests(); break;
            case 5: add_request(); break;   case 6: serve_request(); break;
            case 7: matching(); break;      case 8: route_menu(); break;
            case 0: save_all(); hash_clear(); free(donors); free(heap); printf("Goodbye!\n"); return 0;
        }
    }
}
