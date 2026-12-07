from collections import deque
import heapq

def build_donor_hash(donors):
    table = {}
    for donor in donors:
        table.setdefault(donor["blood_group"], []).append(donor)
    return table

def match_demo_donors(donors, blood_group, city):
    indexed = build_donor_hash(donors)
    matches = indexed.get(blood_group, [])
    return sorted(matches, key=lambda d: (d["city"].lower() != city.lower(),
                                          d["name"].lower()))

def bfs(graph, start):
    visited, order = set(), []
    queue = deque([start])
    while queue:
        node = queue.popleft()
        if node not in visited:
            visited.add(node)
            order.append(node)
            queue.extend(n for n in graph.get(node, []) if n not in visited)
    return order

def dfs(graph, start):
    visited, order, stack = set(), [], [start]
    while stack:
        node = stack.pop()
        if node not in visited:
            visited.add(node)
            order.append(node)
            stack.extend(reversed(graph.get(node, [])))
    return order

class PriorityQueue:
    def __init__(self):
        self.items = []
    def push(self, priority, item):
        heapq.heappush(self.items, (priority, item))
    def pop(self):
        return heapq.heappop(self.items)

def shortest_path(start, end):
    # Fictional demonstration graph; distances are illustrative only.
    graph = {
        "Hospital": {"Central": 2, "East": 5},
        "Central": {"Hospital": 2, "BloodBank": 3},
        "East": {"Hospital": 5, "BloodBank": 2},
        "BloodBank": {"Central": 3, "East": 2}
    }
    distances = {node: float("inf") for node in graph}
    previous = {}
    distances[start] = 0
    pq = [(0, start)]
    while pq:
        dist, node = heapq.heappop(pq)
        if dist != distances[node]:
            continue
        if node == end:
            break
        for neighbor, weight in graph[node].items():
            new_dist = dist + weight
            if new_dist < distances[neighbor]:
                distances[neighbor] = new_dist
                previous[neighbor] = node
                heapq.heappush(pq, (new_dist, neighbor))
    path, node = [], end
    while node in previous:
        path.append(node)
        node = previous[node]
    path.append(start)
    return list(reversed(path)), distances[end]
