#!/usr/bin/env python3
"""Contrôle des fichiers OTA du ZLinky.

Usage : python tests/check_ota.py FICHIER.ota [...]

Le contenu attendu est déduit du nom du fichier :
  ..._normal2limited.ota  en-tête Legacy,  firmware Limited
  ..._limited2normal.ota  en-tête Limited, firmware Legacy
  ..._limited...ota       en-tête et firmware Limited
  autre                   en-tête et firmware Legacy

L'en-tête doit être celui du ZLinky qui REÇOIT le fichier : il compare la
chaîne à la sienne et refuse la mise à jour (ABORT) si elle est différente
(issues 363 et 371).
"""
import hashlib
import os
import re
import struct
import sys

MAKEFILE = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                        "..", "ZLinky", "Build", "mcux", "Makefile")
MANUFACTURER = 0x1037
CONVERSION_VERSION = 255
HEADER_SIZE = 56
IMAGE_OFFSET = HEADER_SIZE + 6      # en-tête + étiquette (2) + longueur (4)
VARIANTS = {                        # type d'image, chaîne, début du SWBuildID
    "Legacy": (1, b"OM15081-RTR-JN5189-0000000000000", b"4000"),
    "Limited": (2, b"OM15081-RTR-LIMITED-JN5189-00000", b"4001"),
}


def firmware_version():
    with open(MAKEFILE, encoding="utf-8", errors="replace") as f:
        return int(re.search(r"^VERSION\s*=\s*(\d+)", f.read(), re.M).group(1))


def expected(path, version):
    """(variante de l'en-tête, variante du firmware, version de l'en-tête)"""
    name = os.path.basename(path).lower()
    if "normal2limited" in name:
        return "Legacy", "Limited", CONVERSION_VERSION
    if "limited2normal" in name:
        return "Limited", "Legacy", CONVERSION_VERSION
    variant = "Limited" if "limited" in name else "Legacy"
    return variant, variant, version


def check(path, version):
    with open(path, "rb") as f:
        data = f.read()
    print(f"{path}\n  sha256 {hashlib.sha256(data).hexdigest()}")
    if len(data) < IMAGE_OFFSET:
        print("  ERREUR fichier trop court")
        return False

    source, target, header_version = expected(path, version)
    ok = True

    def verify(label, found, wanted):
        nonlocal ok
        good = found == wanted
        ok = ok and good
        print(f"  {'ok    ' if good else 'ERREUR'} {label} : {found}"
              + ("" if good else f" (attendu : {wanted})"))

    magic, _, header_size, _, manufacturer, image_type, file_version, _ = \
        struct.unpack_from("<IHHHHHIH", data, 0)
    total, tag, length = struct.unpack_from("<IHI", data, 52)
    image = data[IMAGE_OFFSET:]

    verify("signature OTA", hex(magic), hex(0x0BEEF11E))
    verify("taille d'en-tête", header_size, HEADER_SIZE)
    verify("fabricant", hex(manufacturer), hex(MANUFACTURER))
    verify("type d'image", image_type, VARIANTS[source][0])
    verify("version", file_version, header_version)
    verify("chaîne d'en-tête", data[20:52].decode("latin-1"),
           VARIANTS[source][1].decode())
    verify("taille totale", total, len(data))
    verify("bloc firmware", (tag, length), (0, len(image)))

    # Identité que le ZLinky prendra une fois mis à jour.
    verify("firmware contenu",
           sorted({s.decode() for s in re.findall(rb"400[01]-\d{4}", image)}),
           [f"{VARIANTS[target][2].decode()}-{version:04d}"])
    verify("chaîne dans le firmware",
           sorted({s.decode() for _, s, _ in VARIANTS.values() if s in image}),
           [VARIANTS[target][1].decode()])
    return ok


def main(paths):
    if not paths:
        print(__doc__)
        return 2
    version = firmware_version()
    results = [check(p, version) for p in paths]
    print("\nTous les fichiers sont corrects." if all(results)
          else "\nAu moins un fichier est incorrect.")
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
