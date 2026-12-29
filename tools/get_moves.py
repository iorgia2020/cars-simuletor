"""Downloads the movements of the people that tools/build_people.py needs and that are not in the repository (150 MB):
Microsoft Rocketbox Avatar Library, (c) Microsoft, MIT License. Usage: python3 tools/get_moves.py"""
import pathlib, urllib.request, urllib.error

HERE = pathlib.Path(__file__).resolve().parent.parent / "assets" / "people"
BASE = "https://raw.githubusercontent.com/microsoft/Microsoft-Rocketbox/master/Assets/Animations/all_animations_max_motextr_%s/%s"

for name in (HERE / "moves.txt").read_text().split():
    to = HERE / "moves" / name
    if to.exists():
        continue
    for kind in ("static", "xy"):
        try:
            data = urllib.request.urlopen(BASE % (kind, name), timeout=60).read()
        except urllib.error.HTTPError:
            continue
        to.write_bytes(data)
        print(name, len(data) // 1024, "kB")
        break
    else:
        print("not found:", name)
