# Δωμάτιο που είναι πάντα ανοιχτό / A room that is always open

Οι παίκτες μπορούν να ανοίγουν δωμάτια μέσα από το παιχνίδι (Online > Άνοιξε δωμάτιο). Αυτό το πρόγραμμα χρειάζεται μόνο
αν θέλεις ένα δωμάτιο που μένει ανοιχτό όλη μέρα, σε έναν υπολογιστή που δεν κλείνει ή σε νοικιασμένο server (VPS).

## Windows
`game\GreeceCarServer.exe --name "Παρέα Αθήνας"`

## Linux
```
g++ -std=c++20 -O2 -Isrc server/main.cpp src/online/Socket.cpp src/online/Server.cpp -o greece-car-server -pthread
./greece-car-server --name "Παρέα Αθήνας"
```

- Άνοιξε τη θύρα **UDP 47650** στο τείχος προστασίας (και στο router, αν είναι σπίτι).
- Θέλει πολύ λίγα: για 32 παίκτες περίπου 5 Mbit/s και σχεδόν καθόλου επεξεργαστή.
- `--help` δείχνει όλες τις επιλογές: παίκτες, ώρα, καιρός.
- Για να το βλέπουν **όλοι** οι παίκτες στη λίστα τους, βάλε τη διεύθυνση σε μια γραμμή του `online/rooms.txt` στον κλάδο `main`.
  Το παιχνίδι διαβάζει αυτό το αρχείο κάθε φορά που ανοίγει η σελίδα Online.

## English
Players can open rooms inside the game. This program is only for a room that stays open all day. Open UDP port 47650,
start it, and put its address into `online/rooms.txt` on the branch `main`: every player then sees it in the list.
