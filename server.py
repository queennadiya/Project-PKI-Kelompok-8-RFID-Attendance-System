from flask import Flask, request, jsonify
import sqlite3, datetime

app = Flask(__name__)
DB = "data.db"
VALID = {"red", "green", "blue"}

# Create the table on first run
with sqlite3.connect(DB) as c:
    c.execute("""CREATE TABLE IF NOT EXISTS events(
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        device TEXT, color TEXT, ts TEXT)""")

@app.post("/api/button")
def button():
    d = request.get_json(silent=True) or {}
    color = d.get("color")
    device = d.get("device", "esp32-1")

    if color not in VALID:
        print(f"Rejected data: {d}", flush=True)
        return jsonify(ok=False, error="invalid color"), 400

    ts = datetime.datetime.now().isoformat(timespec="seconds")
    with sqlite3.connect(DB) as c:
        c.execute("INSERT INTO events(device,color,ts) VALUES(?,?,?)",
                  (device, color, ts))

    print(f"[{ts}] {device} pressed: {color}", flush=True)
    return jsonify(ok=True)

@app.get("/api/events")
def events():
    with sqlite3.connect(DB) as c:
        rows = c.execute(
            "SELECT id,device,color,ts FROM events ORDER BY id DESC LIMIT 50"
        ).fetchall()
    return jsonify([dict(id=r[0], device=r[1], color=r[2], ts=r[3]) for r in rows])

if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000)
