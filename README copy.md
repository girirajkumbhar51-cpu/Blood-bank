# Smart Blood Bank & Donor Matching Network

Educational DSA project using Python, Flask, HTML/CSS and SQLite.

## Run on Windows (VS Code terminal)
```powershell
python -m venv venv
.\venv\Scripts\Activate.ps1
python -m pip install flask
python app.py
```
If activation is blocked:
```powershell
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass
.\venv\Scripts\Activate.ps1
```
Open http://127.0.0.1:5000 and keep the terminal running. Stop with Ctrl+C.

## Pages
- `/` Dashboard
- `/donors` Register/view synthetic demo donors
- `/requests` Add/view demo requests
- `/matching?blood_group=O%2B&city=Pune` Hash-table lookup and sorting demo
- `/route` Dijkstra shortest-path demonstration

## DSA notes
Hash table and sorting are used in the matching page. Dijkstra is used in the route page. BFS, DFS and PriorityQueue are implemented in `algorithms.py` as demonstrations, but are not connected to website routes.

## Important limitation
This is not a real blood bank or medical decision system. It uses synthetic demo records, does not check clinical compatibility or donor eligibility, and uses a fictional route graph. Real-world decisions must be made by qualified professionals. Do not enter real personal or contact information.
