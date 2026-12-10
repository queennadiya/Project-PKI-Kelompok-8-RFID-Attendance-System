"""Demo keamanan untuk laporan pengujian: membuktikan CONFIDENTIALITY, INTEGRITY, AUTHENTICATION, dan anti-REPLAY.

Cara pakai (di folder server, SAAT `py app.py` sedang berjalan di jendela lain):
    py demo_serangan.py

Skrip ini bertindak sebagai "penyerang" dan menjalankan 5 uji terhadap server.
Data presensi TIDAK berubah (memakai ID palsu DEMO000). Lihat juga jendela app.py,
yang mencetak baris [SERVER] untuk tiap penolakan.
"""
import os, sys, urllib.request, urllib.error
import ascon

BASE = os.path.dirname(os.path.abspath(__file__))
KEY = bytes.fromhex(open(os.path.join(BASE, "keys", "ascon.key")).read().strip())
URL = sys.argv[1] if len(sys.argv) > 1 else "http://localhost:5000/api/tap"
DEV = b"ESP32-01"


def kirim(body):
    req = urllib.request.Request(URL, data=body.encode(), headers={"Content-Type": "text/plain"})
    try:
        with urllib.request.urlopen(req, timeout=5) as r:
            return r.status
    except urllib.error.HTTPError as e:
        return e.code
    except Exception as e:
        sys.exit("Tidak bisa menghubungi server (%s). Pastikan 'py app.py' sedang berjalan." % e)


def paket(plaintext, nonce, key=KEY, dev=DEV, ubah_bit=False):
    blob = bytearray(ascon.encrypt(key, nonce, dev, plaintext))   # ciphertext + tag
    if ubah_bit:
        blob[0] ^= 0x01                                           # ubah tepat 1 bit
    return "%s.%s.%s" % (dev.decode(), nonce.hex().upper(), bytes(blob).hex().upper())


def hex_ct(plaintext, nonce):
    return ascon.encrypt(KEY, nonce, DEV, plaintext)[:-16].hex().upper()


pt = b"T|DEMO000|00000000|1"
n1 = os.urandom(16)
asli = paket(pt, n1)
print("Plaintext asli :", pt.decode())

print("\n[Uji 1] Pengiriman normal (CIA valid)")
print("   -> server membalas", kirim(asli), " (200 = diterima, tag valid, plaintext pulih)")

print("\n[Uji 2] Confidentiality: penyadap menangkap paket di jaringan")
c1, c2 = hex_ct(pt, os.urandom(16)), hex_ct(pt, os.urandom(16))
print("   Ciphertext tertangkap #1:", c1)
print("   Ciphertext tertangkap #2:", c2, " (plaintext SAMA, nonce beda)")
print("   Teks asli terbaca di ciphertext?", "YA (gagal)" if pt.hex().upper() in c1 or b"DEMO000".hex().upper() in c1 else "TIDAK (berhasil)")
print("   Dua ciphertext identik?", "YA (gagal)" if c1 == c2 else "TIDAK (berhasil)")

print("\n[Uji 3] Integrity: 1 bit ciphertext diubah (tampering)")
print("   -> server membalas", kirim(paket(pt, os.urandom(16), ubah_bit=True)), " (403 = tag tidak cocok, ditolak)")
print("   Associated Data (ID perangkat) diubah:")
print("   -> server membalas", kirim(paket(pt, os.urandom(16), dev=DEV).replace("ESP32-01", "ESP32-02", 1)), " (403 = ditolak)")

print("\n[Uji 4] Authentication: penyerang memakai kunci rahasia PALSU")
kunci_palsu = os.urandom(16)
print("   -> server membalas", kirim(paket(pt, os.urandom(16), key=kunci_palsu)), " (403 = ditolak, pengirim tidak terautentikasi)")

print("\n[Uji 5] Replay: pesan sah yang SAMA dikirim ulang")
print("   -> server membalas", kirim(asli), " (409 = nonce sudah pernah dipakai, ditolak)")

print("\nSelesai. Lihat jendela 'py app.py' untuk baris [SERVER] yang menjelaskan tiap penolakan.")
print("Catatan: penolakan balasan palsu di sisi ESP32 (tanda tangan Ed25519) diuji lewat benchmark_esp32.ino (bagian UJI KEAMANAN).")
