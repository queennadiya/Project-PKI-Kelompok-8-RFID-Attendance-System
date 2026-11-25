import os, sqlite3, secrets, hmac, time
from datetime import datetime
from functools import wraps
from flask import (Flask, g, request, session, redirect, url_for, render_template,
                   abort, flash)
from werkzeug.security import check_password_hash
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
import ascon

BASE = os.path.dirname(os.path.abspath(__file__))
DB_PATH = os.path.join(BASE, "attendance.db")
KEY = bytes.fromhex(open(os.path.join(BASE, "keys", "ascon.key")).read().strip())
VERBOSE = True   # print crypto details in the app.py window (useful for the report / demo)
SIGNER = Ed25519PrivateKey.from_private_bytes(bytes.fromhex(open(os.path.join(BASE, "keys", "ed25519.priv")).read().strip()))

app = Flask(__name__)
app.secret_key = open(os.path.join(BASE, "keys", "flask.secret")).read().strip()
app.config.update(SESSION_COOKIE_HTTPONLY=True, SESSION_COOKIE_SAMESITE="Lax")


# ---------------------------------------------------------------- helpers
def now():
    return datetime.now().strftime("%Y-%m-%d %H:%M:%S")


def get_db():
    if "db" not in g:
        g.db = sqlite3.connect(DB_PATH)
        g.db.row_factory = sqlite3.Row
        g.db.execute("PRAGMA foreign_keys = ON")
    return g.db


@app.teardown_appcontext
def close_db(_):
    db = g.pop("db", None)
    if db: db.close()


def csrf_token():
    if "csrf" not in session:
        session["csrf"] = secrets.token_hex(16)
    return session["csrf"]


app.jinja_env.globals["csrf_token"] = csrf_token


@app.before_request
def csrf_protect():
    # /api/tap is authenticated by ASCON instead of cookies
    if request.method == "POST" and request.endpoint != "api_tap":
        if not hmac.compare_digest(session.get("csrf", ""), request.form.get("csrf", "")):
            abort(400)


def login_required(f):
    @wraps(f)
    def w(*a, **k):
        if "user" not in session: return redirect(url_for("login"))
        return f(*a, **k)
    return w


def admin_required(f):
    @wraps(f)
    @login_required
    def w(*a, **k):
        if session.get("role") != "admin": abort(403)
        return f(*a, **k)
    return w


def active_session(db):
    return db.execute("""SELECT s.*, c.name AS class_name FROM sessions s
                         JOIN classes c ON c.id = s.class_id
                         WHERE s.ended_at IS NULL ORDER BY s.id DESC LIMIT 1""").fetchone()


def student_stats(db, sid):
    """Per-class attendance for one student + overall percentage."""
    rows = db.execute("""
      SELECT c.id, c.name, c.lecturer, c.schedule,
        (SELECT COUNT(*) FROM sessions s WHERE s.class_id = c.id) AS total,
        (SELECT COUNT(*) FROM attendance a JOIN sessions s ON s.id = a.session_id
          WHERE s.class_id = c.id AND a.student_id = e.student_id) AS present
      FROM enrollments e JOIN classes c ON c.id = e.class_id
      WHERE e.student_id = ? ORDER BY c.id""", (sid,)).fetchall()
    out = [dict(r, pct=round(100 * r["present"] / r["total"]) if r["total"] else 0) for r in rows]
    tot = sum(r["total"] for r in out); pres = sum(r["present"] for r in out)
    return out, (round(100 * pres / tot) if tot else 0)


# ---------------------------------------------------------------- auth
FAILS = {}   # ip -> [timestamps]  (very small brute-force limiter)


@app.route("/login", methods=["GET", "POST"])
def login():
    if request.method == "POST":
        ip = request.remote_addr
        recent = [t for t in FAILS.get(ip, []) if time.time() - t < 300]
        FAILS[ip] = recent
        if len(recent) >= 5:
            flash("Too many failed attempts. Wait 5 minutes.")
            return render_template("login.html"), 429
        u = get_db().execute("SELECT * FROM users WHERE username=?", (request.form.get("username", "").strip(),)).fetchone()
        if u and check_password_hash(u["password_hash"], request.form.get("password", "")):
            session.clear()
            session.update(user=u["username"], role=u["role"], student_id=u["student_id"])
            csrf_token()
            return redirect(url_for("index"))
        FAILS[ip].append(time.time())
        flash("Wrong username or password.")
    return render_template("login.html")


@app.post("/logout")
@login_required
def logout():
    session.clear()
    return redirect(url_for("login"))


# ---------------------------------------------------------------- pages
@app.route("/")
@login_required
def index():
    if session["role"] != "admin":
        return redirect(url_for("student_page", sid=session["student_id"]))
    db = get_db()
    classes = db.execute("""
      SELECT c.*,
        (SELECT COUNT(*) FROM enrollments e WHERE e.class_id = c.id) AS enrolled,
        (SELECT COUNT(*) FROM sessions s WHERE s.class_id = c.id) AS sessions,
        (SELECT COUNT(*) FROM attendance a JOIN sessions s ON s.id = a.session_id WHERE s.class_id = c.id) AS present
      FROM classes c ORDER BY c.id""").fetchall()
    classes = [dict(c, pct=round(100 * c["present"] / (c["sessions"] * c["enrolled"])) if c["sessions"] and c["enrolled"] else 0) for c in classes]
    recent = db.execute("""
      SELECT t.*, s.full_name FROM tap_log t LEFT JOIN students s ON s.student_id = t.student_id
      ORDER BY t.id DESC LIMIT 15""").fetchall()
    return render_template("dashboard.html", classes=classes, active=active_session(db), recent=recent)


@app.route("/students")
@admin_required
def students():
    db = get_db()
    rows = []
    for s in db.execute("SELECT * FROM students ORDER BY student_id").fetchall():
        stats, overall = student_stats(db, s["student_id"])
        rows.append(dict(s, classes=[c["name"] for c in stats], overall=overall))
    return render_template("students.html", students=rows)


@app.route("/student/<sid>")
@login_required
def student_page(sid):
    if session["role"] != "admin" and session.get("student_id") != sid:
        abort(403)
    db = get_db()
    s = db.execute("SELECT * FROM students WHERE student_id=?", (sid,)).fetchone()
    if not s: abort(404)
    stats, overall = student_stats(db, sid)
    taps = db.execute("""SELECT a.tapped_at, c.name AS class_name FROM attendance a
                         JOIN sessions se ON se.id = a.session_id JOIN classes c ON c.id = se.class_id
                         WHERE a.student_id=? ORDER BY a.id DESC LIMIT 50""", (sid,)).fetchall()
    all_classes = db.execute("SELECT * FROM classes ORDER BY id").fetchall()
    enrolled = {c["id"] for c in stats}
    return render_template("student.html", s=s, stats=stats, overall=overall, taps=taps,
                           all_classes=all_classes, enrolled=enrolled)


@app.post("/student/<sid>/classes")
@admin_required
def set_classes(sid):
    db = get_db()
    ids = {int(x) for x in request.form.getlist("class_id") if x.isdigit()}
    db.execute("DELETE FROM enrollments WHERE student_id=?", (sid,))
    for cid in ids:
        db.execute("INSERT OR IGNORE INTO enrollments VALUES(?,?)", (sid, cid))
    db.commit()
    flash("Classes updated.")
    return redirect(url_for("student_page", sid=sid))


@app.post("/student/<sid>/card/reset")
@admin_required
def card_reset(sid):
    db = get_db()
    db.execute("UPDATE students SET card_uid=NULL WHERE student_id=?", (sid,))
    db.commit()
    flash("Card forgotten. The next card tapped with this student ID will be registered.")
    return redirect(url_for("student_page", sid=sid))


@app.route("/log")
@admin_required
def log():
    rows = get_db().execute("""
      SELECT t.*, s.full_name, c.name AS class_name FROM tap_log t
      LEFT JOIN students s ON s.student_id = t.student_id
      LEFT JOIN sessions se ON se.id = t.session_id LEFT JOIN classes c ON c.id = se.class_id
      ORDER BY t.id DESC LIMIT 300""").fetchall()
    return render_template("log.html", rows=rows)


@app.post("/session/start")
@admin_required
def session_start():
    db = get_db()
    cid = request.form.get("class_id", type=int)
    if not db.execute("SELECT 1 FROM classes WHERE id=?", (cid,)).fetchone(): abort(400)
    db.execute("UPDATE sessions SET ended_at=? WHERE ended_at IS NULL", (now(),))
    db.execute("INSERT INTO sessions(class_id, started_at) VALUES(?,?)", (cid, now()))
    db.commit()
    return redirect(url_for("index"))


@app.post("/session/end")
@admin_required
def session_end():
    db = get_db()
    db.execute("UPDATE sessions SET ended_at=? WHERE ended_at IS NULL", (now(),))
    db.commit()
    return redirect(url_for("index"))


# ---------------------------------------------------------------- ESP32 API
def reply(status, req_nonce, name="", cls="", when=""):
    text = ("%s|%s|%s|%s" % (status, name[:20], cls[:16], when)).encode("ascii", "replace")
    rn = os.urandom(16)
    # ASCON: AD = the request nonce, so a reply is only valid for the request it answers
    ct = ascon.encrypt(KEY, rn, req_nonce, text)
    # EdDSA: the server signs (request nonce + reply); the ESP32 only holds the PUBLIC key
    sig = SIGNER.sign(req_nonce + text)
    if VERBOSE:
        print("[SERVER] reply: %s | Ed25519 signature: %s" % (text.decode(), sig.hex().upper()), flush=True)
    return rn.hex() + "." + ct.hex() + "." + sig.hex()


@app.post("/api/tap")
def api_tap():
    parts = request.get_data(as_text=True).strip().split(".")
    if len(parts) != 3: return "bad request", 400
    dev, n_hex, c_hex = parts
    try:
        nonce, blob = bytes.fromhex(n_hex), bytes.fromhex(c_hex)
    except ValueError:
        return "bad request", 400
    if len(nonce) != 16 or not (16 < len(blob) <= 200) or len(dev) > 24: return "bad request", 400

    pt = ascon.decrypt(KEY, nonce, dev.encode(), blob)
    if pt is None:                                    # wrong key or tampered packet
        if VERBOSE: print("[SERVER] ASCON tag INVALID (message altered or wrong key) -> HTTP 403", flush=True)
        return "forbidden", 403
    if VERBOSE: print("[SERVER] ASCON tag VALID | nonce %s | plaintext: %s" % (n_hex.upper(), pt.decode("ascii", "replace")), flush=True)

    db = get_db()
    t = now()
    try:                                              # replay protection
        db.execute("INSERT INTO seen_nonces VALUES(?,?)", (n_hex.lower(), t))
        db.commit()
    except sqlite3.IntegrityError:
        if VERBOSE: print("[SERVER] nonce already used -> replay rejected, HTTP 409", flush=True)
        return "replay", 409

    f = pt.decode("ascii", "replace").split("|")
    if len(f) != 4 or f[0] != "T": return "bad request", 400
    sid, uid = f[1], f[2].upper()

    def done(result, session_id=None, **kw):
        db.execute("INSERT INTO tap_log(tapped_at,student_id,card_uid,device,session_id,result) VALUES(?,?,?,?,?,?)",
                   (t, sid, uid, dev, session_id, result))
        db.commit()
        return reply(result, nonce, **kw)

    s = db.execute("SELECT * FROM students WHERE student_id=?", (sid,)).fetchone()
    if not s: return done("UNK")
    if not s["card_uid"]:                             # first tap of this student's card: remember its UID
        if db.execute("SELECT 1 FROM students WHERE card_uid=?", (uid,)).fetchone():
            return done("UID", name=s["full_name"])   # this physical card already belongs to someone else
        db.execute("UPDATE students SET card_uid=? WHERE student_id=?", (uid, sid))
    elif s["card_uid"].upper() != uid:
        return done("UID", name=s["full_name"])       # same student ID written on a different (copied) card
    act = active_session(db)
    if not act: return done("NOSESS", name=s["full_name"])
    if not db.execute("SELECT 1 FROM enrollments WHERE student_id=? AND class_id=?", (sid, act["class_id"])).fetchone():
        return done("NOENR", act["id"], name=s["full_name"], cls=act["class_name"])
    try:
        db.execute("INSERT INTO attendance(session_id,student_id,tapped_at) VALUES(?,?,?)", (act["id"], sid, t))
    except sqlite3.IntegrityError:
        first = db.execute("SELECT tapped_at FROM attendance WHERE session_id=? AND student_id=?", (act["id"], sid)).fetchone()
        return done("DUP", act["id"], name=s["full_name"], cls=act["class_name"], when=first["tapped_at"][11:])
    return done("OK", act["id"], name=s["full_name"], cls=act["class_name"], when=t[11:])


if __name__ == "__main__":
    # 0.0.0.0 = reachable from other devices on your Wi-Fi (the ESP32)
    app.run(host="0.0.0.0", port=5000, debug=False)
