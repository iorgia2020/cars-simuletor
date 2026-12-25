# Greece Car Simulator

Προσομοιωτής οδήγησης στην πραγματική Ελλάδα, με δική του μηχανή γραφικών (C++20, DirectX 12).

## Παίξε

1. Πάνω δεξιά: **Code > Download ZIP** και μετά «Εξαγωγή όλων».
2. Άνοιξε `game/GreeceCarSimulator.exe`.

Χρειάζεται Windows 10 ή 11 (64-bit) και κάρτα γραφικών με DirectX 12.
Ο χάρτης είναι σε κομμάτια (`game/data/map/greece.map`, `greece-1.map` ...) και πρέπει να μείνουν όλα μαζί.

## Φάκελοι

- `game` το έτοιμο παιχνίδι
- `src`, `shaders` ο κώδικας
- `tools` τα προγράμματα που φτιάχνουν μοντέλα, υφές, ήχους και τον χάρτη
- `third_party` βιβλιοθήκες άλλων

Χτίσιμο: CMake, δες `CMakePresets.json`. Πηγές και άδειες: `game/CREDITS.txt`, `game/LICENSES.txt`. Τι έμεινε: `PLAN.md`.
