"""Sign a card credential:   python issue_card.py <student_id> <card_uid_hex>
Prints the line to paste into the ESP32 Serial Monitor, and records the UID in the database."""
import os, sys, sqlite3
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

BASE = os.path.dirname(os.path.abspath(__file__))
if len(sys.argv) != 3: sys.exit(__doc__)
sid, uid_hex = sys.argv[1], sys.argv[2].replace(":", "").replace(" ", "").upper()
uid = bytes.fromhex(uid_hex)
if len(sid.encode()) > 16: sys.exit("student id must be 16 characters or fewer")

db = sqlite3.connect(os.path.join(BASE, "attendance.db"))
if not db.execute("SELECT 1 FROM students WHERE student_id=?", (sid,)).fetchone():
    sys.exit("unknown student id")
priv = Ed25519PrivateKey.from_private_bytes(bytes.fromhex(open(os.path.join(BASE, "keys", "ed25519.priv")).read().strip()))
msg = sid.encode().ljust(16, b"\0") + uid          # what the ESP32 will verify
sig = priv.sign(msg)
db.execute("UPDATE students SET card_uid=NULL WHERE card_uid=?", (uid_hex,))   # a UID belongs to one student
db.execute("UPDATE students SET card_uid=? WHERE student_id=?", (uid_hex, sid))
db.commit()
print("Paste this into the Serial Monitor, then tap the card again:\n")
print("W %s %s" % (sid, sig.hex()))
