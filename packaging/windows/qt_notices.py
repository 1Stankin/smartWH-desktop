"""Bundle third-party copyright and license notices from the released Qt sources."""
import sys
import tarfile
import urllib.request
from pathlib import PurePosixPath
from zipfile import ZIP_DEFLATED, ZipFile

# Peeled v6.8.3 tags matching the redistributable Qt binaries.
MODULES = {
    "qtbase": "c07c2d5a527a644d36e7853d55132ae38921682f",
    "qtsvg": "c75099a75e81df35e7347a65e301bbf1011831a5",
    "qtimageformats": "3b6b1fb96041f1bc85a8f42593bef2ee7bcdca6c",
    "qttranslations": "abe01d7de31d311db8bc485d4e7e8d0c30493425",
}

with ZipFile(sys.argv[1], "w", ZIP_DEFLATED) as notices:
    for module, revision in MODULES.items():
        url = f"https://codeload.github.com/qt/{module}/tar.gz/{revision}"
        with urllib.request.urlopen(url, timeout=90) as response:
            with tarfile.open(fileobj=response, mode="r|gz") as archive:
                for entry in archive:
                    path = PurePosixPath(entry.name)
                    name = path.name.lower()
                    if entry.isfile() and (
                        name.startswith(("licen", "copying", "copyright", "notice"))
                        or name == "qt_attribution.json"
                        or "LICENSES" in path.parts
                    ):
                        notices.writestr(str(PurePosixPath(module, *path.parts[1:])),
                                         archive.extractfile(entry).read())
