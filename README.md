# Blood Bank System (C)
C port of the Python/Flask DSA project (console, menu-driven, no dependencies).

Build & run: `make && ./bloodbank`  (or `gcc -std=c99 -O2 bloodbank.c -o bloodbank`; works on Windows with MinGW)

| Feature | Data structure / algorithm |
|---|---|
| Donor storage | Dynamic array |
| Blood-group lookup | Hash table (djb2, chaining) |
| Match ranking (same city first, then name) | qsort |
| Emergency requests (urgency, then FIFO) | Min-heap priority queue |
| Route demo | Graph: Dijkstra, BFS, DFS |
| Persistence | `data/donors.txt`, `data/requests.txt` (replaces SQLite) |
