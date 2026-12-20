#!/usr/bin/env python3
"""Generate the QR code that 3DS FBI scans to install Fortbrew (Remote Install -> Scan QR Code)."""
import os
import qrcode
from qrcode.constants import ERROR_CORRECT_M

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "assets", "qr")
os.makedirs(OUT_DIR, exist_ok=True)

URL = "https://github.com/wgsgmilo-bit/fortbrew/releases/download/v1.0.0/fortbrew-3ds.cia"
OUT = os.path.join(OUT_DIR, "fortbrew-3ds-cia-qr.png")

qr = qrcode.QRCode(version=None, error_correction=ERROR_CORRECT_M, box_size=12, border=4)
qr.add_data(URL)
qr.make(fit=True)
img = qr.make_image(fill_color="black", back_color="white").convert("RGB")
img.save(OUT)
print("generated", OUT, "for", URL, "modules:", qr.modules_count)
# Print the URL in a plain-text sidecar for scripts and docs.
with open(os.path.join(OUT_DIR, "fortbrew-3ds-cia-qr.url.txt"), "w") as f:
    f.write(URL + "\n")
