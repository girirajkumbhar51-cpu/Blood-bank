import sqlite3
import os

DB_PATH = os.path.join("database", "blood_bank.db")

def get_db():
    os.makedirs("database", exist_ok=True)
    conn = sqlite3.connect(DB_PATH)
    conn.row_factory = sqlite3.Row
    return conn

def init_db():
    with get_db() as conn:
        conn.execute("""CREATE TABLE IF NOT EXISTS donors (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            name TEXT NOT NULL, blood_group TEXT NOT NULL, city TEXT NOT NULL)""")
        conn.execute("""CREATE TABLE IF NOT EXISTS requests (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            patient TEXT NOT NULL, blood_group TEXT NOT NULL, city TEXT NOT NULL)""")
        count = conn.execute("SELECT COUNT(*) FROM donors").fetchone()[0]
        if count == 0:
            conn.executemany("INSERT INTO donors(name,blood_group,city) VALUES(?,?,?)", [
                ("Aarav Demo", "O+", "Pune"), ("Mira Sample", "A+", "Pune"),
                ("Rohan Demo", "O+", "Mumbai"), ("Anaya Sample", "O-", "Pune")])

def add_donor(name, blood_group, city):
    with get_db() as conn:
        conn.execute("INSERT INTO donors(name,blood_group,city) VALUES(?,?,?)",
                     (name, blood_group, city))

def add_request(patient, blood_group, city):
    with get_db() as conn:
        conn.execute("INSERT INTO requests(patient,blood_group,city) VALUES(?,?,?)",
                     (patient, blood_group, city))

def get_donors():
    with get_db() as conn:
        return [dict(row) for row in conn.execute("SELECT * FROM donors").fetchall()]

def get_requests():
    with get_db() as conn:
        return [dict(row) for row in conn.execute("SELECT * FROM requests").fetchall()]
