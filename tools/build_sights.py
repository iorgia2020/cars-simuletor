"""The sights and islands that the player can discover: src/activities/Sights.inc. Places in degrees (WGS84); the map of the game uses the
Greek Grid without a shift of the datum, see tools/cut_region.py. usage: build_sights.py"""
import os

import pyproj

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
# name, name in English, latitude, longitude, metres from which it counts as seen, one sentence about it
SIGHTS = [
("Ακρόπολη και Παρθενώνας","Acropolis and Parthenon",37.9715,23.7267,520,"Ο Παρθενώνας τελείωσε το 432 π.Χ., στα χρόνια του Περικλή.","The Parthenon was finished in 432 BC, in the time of Pericles."),
("Βουλή των Ελλήνων","Hellenic Parliament",37.9753,23.7370,260,"Χτίστηκε ως παλάτι του βασιλιά Όθωνα, το 1843.","It was built as the palace of King Otto in 1843."),
("Στύλοι του Ολυμπίου Διός","Temple of Olympian Zeus",37.9693,23.7331,280,"Ο ναός χρειάστηκε πάνω από 600 χρόνια για να τελειώσει.","The temple took more than 600 years to finish."),
("Παναθηναϊκό Στάδιο","Panathenaic Stadium",37.9683,23.7411,300,"Εδώ έγιναν οι πρώτοι σύγχρονοι Ολυμπιακοί Αγώνες, το 1896.","The first modern Olympic Games were held here in 1896."),
("Λυκαβηττός","Lycabettus Hill",37.9819,23.7431,520,"Ο ψηλότερος λόφος στο κέντρο της Αθήνας, 277 μέτρα.","The highest hill in the centre of Athens, 277 metres."),
("Ολυμπιακό Στάδιο ΟΑΚΑ","Olympic Stadium OAKA",38.0361,23.7875,520,"Η στέγη του σχεδιάστηκε από τον Σαντιάγο Καλατράβα για το 2004.","Its roof was designed by Santiago Calatrava for 2004."),
("Κέντρο Πολιτισμού Σταύρος Νιάρχος","Stavros Niarchos Cultural Center",37.9396,23.6913,420,"Στεγάζει την Εθνική Βιβλιοθήκη και την Εθνική Λυρική Σκηνή.","It houses the National Library and the National Opera."),
("Στάδιο Ειρήνης και Φιλίας","Peace and Friendship Stadium",37.9426,23.6673,380,"Ανοίγει στον Φαληρικό όρμο, στο Νέο Φάληρο.","It stands at the Faliro bay in Neo Faliro."),
("Ναός του Ποσειδώνα, Σούνιο","Temple of Poseidon, Sounio",37.6502,24.0245,450,"Στέκεται 60 μέτρα πάνω από τη θάλασσα, από το 440 π.Χ. περίπου.","It has stood 60 metres above the sea since about 440 BC."),
("Μαραθώνας, ο Τύμβος","Marathon, the Tumulus",38.1183,23.9782,450,"Εδώ θάφτηκαν οι 192 Αθηναίοι της μάχης του 490 π.Χ.","The 192 Athenians of the battle of 490 BC were buried here."),
("Λίμνη Μαραθώνα","Lake Marathon",38.1665,23.9040,900,"Το φράγμα της, του 1929, είναι ντυμένο με πεντελικό μάρμαρο.","Its dam of 1929 is faced with marble from Penteli."),
("Λίμνη Βουλιαγμένης","Lake Vouliagmeni",37.8078,23.7857,380,"Το νερό της μένει ζεστό όλο τον χρόνο.","Its water stays warm all year round."),
("Ελευσίνα, Αρχαιολογικός χώρος","Eleusis, ancient site",38.0416,23.5387,420,"Εδώ γίνονταν τα Ελευσίνια Μυστήρια.","The Eleusinian Mysteries were held here."),
("Διώρυγα της Κορίνθου","Corinth Canal",37.9348,22.9843,650,"Έχει μήκος 6,3 χιλιόμετρα και άνοιξε το 1893.","It is 6.3 kilometres long and opened in 1893."),
("Αρχαία Κόρινθος","Ancient Corinth",37.9060,22.8790,450,"Ο ναός του Απόλλωνα είναι από τον 6ο αιώνα π.Χ.","The temple of Apollo dates from the 6th century BC."),
("Μυκήνες","Mycenae",37.7308,22.7562,500,"Η Πύλη των Λεόντων είναι πάνω από 3.200 ετών.","The Lion Gate is more than 3,200 years old."),
("Επίδαυρος, το θέατρο","Epidaurus, the theatre",37.5960,23.0792,600,"Στο θέατρο χωράνε περίπου 14.000 θεατές.","The theatre has room for about 14,000 people."),
("Παλαμήδι","Palamidi fortress",37.5616,22.8045,600,"Το κάστρο το έφτιαξαν οι Ενετοί, από το 1711 ως το 1714.","The Venetians built the fortress from 1711 to 1714."),
("Μυστράς","Mystras",37.0740,22.3670,650,"Βυζαντινή πολιτεία, στην πλαγιά του Ταΰγετου.","A Byzantine town on the slope of Taygetos."),
("Μονεμβασιά","Monemvasia",36.6875,23.0480,1100,"Ο βράχος χωρίστηκε από τη στεριά με σεισμό, το 375.","An earthquake cut the rock off from the land in 375."),
("Αρχαία Ολυμπία","Ancient Olympia",37.6379,21.6300,600,"Εδώ ξεκίνησαν οι Ολυμπιακοί Αγώνες, το 776 π.Χ.","The Olympic Games began here in 776 BC."),
("Κάστρο Μεθώνης","Methoni Castle",36.8150,21.7046,500,"Ενετικό κάστρο που μπαίνει μέσα στη θάλασσα.","A Venetian castle that reaches into the sea."),
("Αρχαία Μεσσήνη","Ancient Messene",37.1753,21.9203,700,"Ιδρύθηκε το 369 π.Χ. από τον Επαμεινώνδα.","It was founded in 369 BC by Epaminondas."),
("Γέφυρα Ρίου – Αντιρρίου","Rio – Antirrio bridge",38.3214,21.7730,1500,"Έχει μήκος 2.880 μέτρα και άνοιξε το 2004.","It is 2,880 metres long and opened in 2004."),
("Ναύπακτος, το λιμάνι","Nafpaktos, the port",38.3918,21.8283,400,"Κοντά εδώ έγινε η ναυμαχία του 1571.","The sea battle of 1571 took place near here."),
("Δελφοί","Delphi",38.4824,22.5010,600,"Για τους αρχαίους ήταν ο ομφαλός της γης.","For the ancients it was the navel of the earth."),
("Αράχοβα","Arachova",38.4797,22.5870,500,"Χωριό στα 950 μέτρα, κάτω από τον Παρνασσό.","A village at 950 metres below Mount Parnassus."),
("Θερμοπύλες, ο Λεωνίδας","Thermopylae, Leonidas",38.7966,22.5366,400,"Οι 300 του Λεωνίδα στάθηκαν εδώ το 480 π.Χ.","Leonidas and his 300 stood here in 480 BC."),
("Μετέωρα, Μεγάλο Μετέωρο","Meteora, Great Meteoron",39.7265,21.6266,700,"Το μοναστήρι ιδρύθηκε τον 14ο αιώνα, πάνω στον βράχο.","The monastery was founded in the 14th century, on top of the rock."),
("Μετέωρα, Άγιος Στέφανος","Meteora, Saint Stephen",39.7096,21.6390,450,"Το μόνο μοναστήρι των Μετεώρων χωρίς σκαλιά.","The only monastery of Meteora without stairs."),
("Βόλος, η παραλία","Volos, the seafront",39.3600,22.9430,450,"Από εδώ ξεκίνησε, λέει ο μύθος, η Αργώ.","The myth says that the Argo sailed from here."),
("Ιωάννινα, το Κάστρο","Ioannina, the Castle",39.6722,20.8620,550,"Δίπλα στη λίμνη Παμβώτιδα, το κάστρο του Αλή Πασά.","Beside Lake Pamvotida, the castle of Ali Pasha."),
("Δωδώνη","Dodona",39.5465,20.7878,500,"Το αρχαιότερο μαντείο της Ελλάδας.","The oldest oracle of Greece."),
("Μέτσοβο","Metsovo",39.7702,21.1829,600,"Χωριό της Πίνδου, σε υψόμετρο 1.150 μέτρων.","A village in the Pindus at 1,150 metres."),
("Λευκός Πύργος","White Tower",40.6264,22.9484,350,"Το σύμβολο της Θεσσαλονίκης, από τον 15ο αιώνα.","The symbol of Thessaloniki, from the 15th century."),
("Αψίδα του Γαλερίου, Καμάρα","Arch of Galerius",40.6323,22.9518,300,"Χτίστηκε γύρω στο 300 μ.Χ.","It was built around the year 300."),
("Θεσσαλονίκη, Επταπύργιο","Thessaloniki, Heptapyrgion",40.6444,22.9622,420,"Το κάστρο στην κορυφή της Άνω Πόλης.","The fortress at the top of the old upper town."),
("Βεργίνα, οι βασιλικοί τάφοι","Vergina, the royal tombs",40.4868,22.3205,500,"Ο τάφος του Φιλίππου βρέθηκε εδώ το 1977.","The tomb of Philip was found here in 1977."),
("Πέλλα","Pella",40.7600,22.5210,700,"Εδώ γεννήθηκε ο Μέγας Αλέξανδρος.","Alexander the Great was born here."),
("Καβάλα, το Υδραγωγείο","Kavala, the Aqueduct",40.9385,24.4168,350,"Οι Καμάρες έφερναν νερό στην πόλη.","The arches brought water to the town."),
("Φίλιπποι","Philippi",41.0130,24.2862,650,"Η μεγάλη μάχη των Ρωμαίων έγινε εδώ το 42 π.Χ.","The great Roman battle was fought here in 42 BC."),
("Μύκονος, οι Ανεμόμυλοι","Mykonos, the windmills",37.4443,25.3259,350,"Οι Κάτω Μύλοι άλεθαν σιτάρι από τον 16ο αιώνα.","The Kato Myli have ground wheat since the 16th century."),
("Μύκονος, Παλιό λιμάνι","Mykonos, the old port",37.4472,25.3290,300,"Εδώ έζησε για χρόνια ο Πέτρος, ο πελεκάνος.","Petros the pelican lived here for years."),
("Σαντορίνη, Οία","Santorini, Oia",36.4618,25.3753,550,"Γνωστή σε όλο τον κόσμο για το ηλιοβασίλεμα.","Known all over the world for its sunset."),
("Σαντορίνη, Φηρά","Santorini, Fira",36.4166,25.4324,450,"Στέκεται περίπου 260 μέτρα πάνω από τη θάλασσα.","It stands about 260 metres above the sea."),
("Σαντορίνη, Ακρωτήρι","Santorini, Akrotiri",36.3515,25.4035,450,"Μια πόλη που σκέπασε η τέφρα του ηφαιστείου.","A town that was buried by the ash of the volcano."),
("Κνωσός","Knossos",35.2980,25.1632,500,"Το μεγαλύτερο μινωικό ανάκτορο.","The largest Minoan palace."),
("Ηράκλειο, ο Κούλες","Heraklion, Koules fortress",35.3445,25.1370,500,"Ενετικό φρούριο στην είσοδο του λιμανιού.","A Venetian fortress at the entrance of the port."),
("Χανιά, το Ενετικό λιμάνι","Chania, the Venetian harbour",35.5180,24.0175,500,"Ο φάρος του είναι από τους παλιότερους της Μεσογείου.","Its lighthouse is one of the oldest of the Mediterranean."),
("Ρέθυμνο, η Φορτέτσα","Rethymno, the Fortezza",35.3720,24.4710,450,"Οι Ενετοί την έχτισαν τον 16ο αιώνα.","The Venetians built it in the 16th century."),
("Σπιναλόγκα, από την Πλάκα","Spinalonga, seen from Plaka",35.2990,25.7280,600,"Το νησί φαίνεται απέναντι από το χωριό Πλάκα.","The island lies opposite the village of Plaka."),
("Ρόδος, Παλάτι του Μεγάλου Μαγίστρου","Rhodes, Palace of the Grand Master",36.4458,28.2242,500,"Το έχτισαν οι Ιππότες τον 14ο αιώνα.","The Knights built it in the 14th century."),
("Λίνδος","Lindos",36.0915,28.0850,650,"Ακρόπολη 116 μέτρα πάνω από τη θάλασσα.","An acropolis 116 metres above the sea."),
("Κέρκυρα, Παλαιό Φρούριο","Corfu, Old Fortress",39.6235,19.9265,600,"Η τάφρος του έκανε την άκρη της πόλης νησί.","Its moat turned the edge of the town into an island."),
("Κέρκυρα, Αχίλλειο","Corfu, Achilleion",39.5625,19.9045,450,"Το παλάτι της αυτοκράτειρας Ελισάβετ, από το 1890.","The palace of Empress Elisabeth, from 1890."),
("Πόρος, το Ρολόι","Poros, the Clock Tower",37.4990,23.4540,450,"Φαίνεται από όλο το στενό του Γαλατά.","It can be seen from the whole strait of Galatas."),
("Αίγινα, ναός της Αφαίας","Aegina, temple of Aphaia",37.7543,23.5333,450,"Κοντά στο 500 π.Χ., με θέα τον Σαρωνικό.","From about 500 BC, with a view of the Saronic Gulf."),
("Πλαστήρα, η λίμνη","Lake Plastiras",39.2900,21.7400,2500,"Τεχνητή λίμνη στα 750 μέτρα, από το 1959.","An artificial lake at 750 metres, from 1959."),
("Βυτίνα","Vytina",37.6650,22.1880,600,"Ορεινό χωριό της Αρκαδίας, στα 1.000 μέτρα.","A mountain village of Arcadia at 1,000 metres."),
("Ναυαρίνο, Πύλος","Pylos, Navarino bay",36.9130,21.6960,500,"Εδώ έγινε η ναυμαχία του 1827.","The sea battle of 1827 was fought here."),
]
# islands: middle, metres around it
ISLANDS = [
    ('Κρήτη', 'Crete', 35.23, 24.90, 140000), ('Ρόδος', 'Rhodes', 36.20, 27.96, 40000), ('Κέρκυρα', 'Corfu', 39.60, 19.85, 30000), ('Μύκονος', 'Mykonos', 37.445, 25.37, 9000),
    ('Σαντορίνη', 'Santorini', 36.40, 25.43, 10000), ('Πόρος', 'Poros', 37.515, 23.475, 3400), ('Αίγινα', 'Aegina', 37.73, 23.49, 8000), ('Σαλαμίνα', 'Salamis', 37.93, 23.49, 8000),
    ('Νάξος', 'Naxos', 37.06, 25.48, 18000), ('Πάρος', 'Paros', 37.08, 25.19, 11000), ('Τήνος', 'Tinos', 37.60, 25.13, 12000), ('Άνδρος', 'Andros', 37.84, 24.87, 18000),
    ('Σύρος', 'Syros', 37.43, 24.91, 8500), ('Μήλος', 'Milos', 36.69, 24.43, 11000), ('Ίος', 'Ios', 36.72, 25.31, 8000), ('Κως', 'Kos', 36.80, 27.10, 24000), ('Σάμος', 'Samos', 37.75, 26.83, 22000),
    ('Χίος', 'Chios', 38.40, 26.03, 26000), ('Λέσβος', 'Lesvos', 39.20, 26.28, 38000), ('Λήμνος', 'Lemnos', 39.92, 25.23, 19000), ('Θάσος', 'Thasos', 40.68, 24.65, 14000),
    ('Ζάκυνθος', 'Zakynthos', 37.79, 20.78, 18000), ('Κεφαλονιά', 'Kefalonia', 38.25, 20.57, 26000), # these two have a bridge: only circles that do not touch the mainland
    ('Λευκάδα', 'Lefkada', 38.72, 20.64, 9000), ('Λευκάδα', 'Lefkada', 38.83, 20.705, 1100), ('Εύβοια', 'Euboea', 38.46, 23.635, 2500), ('Εύβοια', 'Euboea', 38.40, 23.80, 3000), ('Εύβοια', 'Euboea', 38.40, 24.04, 7000),
    ('Εύβοια', 'Euboea', 38.63, 24.05, 14000), ('Εύβοια', 'Euboea', 38.02, 24.42, 9000), ('Εύβοια', 'Euboea', 38.80, 23.47, 9000), ('Εύβοια', 'Euboea', 38.95, 23.15, 8000),
    ('Σκιάθος', 'Skiathos', 39.17, 23.46, 7000), ('Σκόπελος', 'Skopelos', 39.13, 23.68, 9500), ('Σκύρος', 'Skyros', 38.87, 24.55, 14000), ('Κάρπαθος', 'Karpathos', 35.62, 27.13, 25000),
    ('Ύδρα', 'Hydra', 37.33, 23.46, 9500)]

# cars that somebody has forgotten: near here, id of the car, number of its paint, how much of it is left, how one hears of it
BARNS = [
    ('Κερατέα', 'Keratea', 37.780, 23.985, 'vw_new_beetle_2001', 10, .18, 'Ένας παππούς στην Κερατέα έχει έναν Σκαραβαίο που δεν πρόλαβε να φτιάξει.', 'An old man near Keratea has a Beetle that he never got round to mending.'),
    ('Παιανία', 'Paiania', 37.950, 23.870, 'citroen_c3_2005', 6, .22, 'Κάτω από μια συκιά στην Παιανία σαπίζει ένα γαλάζιο C3.', 'A light blue C3 rots below a fig tree near Paiania.'),
    ('Πάρνηθα', 'Parnitha', 38.110, 23.745, 'mercedes_c200_coupe_2017', 1, .12, 'Λένε ότι στους πρόποδες της Πάρνηθας είναι παρατημένη μια Mercedes.', 'They say that a Mercedes was left at the foot of Parnitha.'),
    ('Πόρος', 'Poros', 37.523, 23.475, 'nissan_micra_2014', 8, .25, 'Στον Πόρο κάποιος άφησε ένα κίτρινο Micra και δεν γύρισε ποτέ.', 'On Poros somebody left a yellow Micra and never came back.'),
    ('Καλαφάτης, Μύκονος', 'Kalafatis, Mykonos', 37.447, 25.420, 'audi_a2_2002', 0, .20, 'Στη Μύκονο, στον δρόμο για τον Καλαφάτη, σκουριάζει ένα άσπρο Audi.', 'On Mykonos, on the way to Kalafatis, a white Audi is rusting.'),
    ('Άρια Ναυπλίου', 'Aria near Nafplio', 37.560, 22.840, 'mini_cooper_s_2015', 4, .20, 'Ανάμεσα στις πορτοκαλιές του Ναυπλίου κρύβεται ένα Mini.', 'A Mini hides between the orange trees of Nafplio.'),
    ('Αράχοβα', 'Arachova', 38.485, 22.600, 'jeep_wrangler_rubicon_2003', 9, .16, 'Ο χιονιάς βρήκε ένα Jeep στην Αράχοβα, και έμεινε εκεί.', 'The snow caught a Jeep near Arachova, and there it stayed.'),
    ('Πορταριά Πηλίου', 'Portaria, Pelion', 39.388, 23.000, 'audi_tt_2008', 5, .16, 'Στο Πήλιο, κάτω από καστανιές, ένα TT περιμένει.', 'On Pelion, below the chestnut trees, a TT is waiting.'),
    ('Μέτσοβο', 'Metsovo', 39.785, 21.200, 'nissan_patrol_1995', 7, .15, 'Ένα Patrol δεν κατέβηκε ποτέ από το Μέτσοβο.', 'A Patrol never came down from Metsovo.'),
    ('Πανόραμα Θεσσαλονίκης', 'Panorama, Thessaloniki', 40.590, 23.040, 'seat_leon_fr_2015', 4, .20, 'Στο Πανόραμα έχουν ένα Leon που κανείς δεν το παίρνει μπρος.', 'In Panorama there is a Leon that nobody can start.')]
# fast drivers that everybody knows: name, town, place, id of the car, level that is needed, money, how good, 0-100 km/h against a car from the factory, what they say
LEGENDS = [
    ('Η Ντίνα', 'Dina', 'Ανάβυσσος', 'Anavyssos', 37.728, 23.935, 'mini_cooper_s_2021', 3, 1500, .72, 0.95, 'Την παραλιακή την ξέρω με κλειστά μάτια.', 'I know the coast road with my eyes closed.'),
    ('Ο Τάσος ο Καλαμαριώτης', 'Tasos', 'Θεσσαλονίκη', 'Thessaloniki', 40.600, 22.952, 'seat_leon_fr_2015', 6, 2500, .75, 0.92, 'Χαλαρά. Εγώ δεν βιάζομαι ποτέ.', 'Easy. I am never in a hurry.'),
    ('Ο Μανωλιός', 'Manolios', 'Ηράκλειο', 'Heraklion', 35.330, 25.130, 'nissan_patrol_1995', 9, 3500, .80, 0.62, 'Στην Κρήτη οι στροφές είναι δικές μου.', 'On Crete the bends are mine.'),
    ('Η Βασιλική', 'Vasiliki', 'Ιωάννινα', 'Ioannina', 39.665, 20.850, 'vw_new_beetle_2001', 12, 5000, .82, 0.62, 'Στην ομίχλη φαίνεται ποιος οδηγεί.', 'In the fog one sees who can drive.'),
    ('Ο Στρατής', 'Stratis', 'Πάτρα', 'Patras', 38.246, 21.735, 'mercedes_c200_coupe_2017', 15, 7000, .85, 0.72, 'Πρώτα τερματίζω, μετά γιορτάζω.', 'First I finish, then I celebrate.'),
    ('Η Ρέα', 'Rea', 'Μύκονος', 'Mykonos', 37.445, 25.345, 'tesla_model_3_2021', 18, 9000, .88, 0.88, 'Δεν θα με ακούσεις να έρχομαι.', 'You will not hear me coming.'),
    ('Ο Λεωνίδας', 'Leonidas', 'Λάρισα', 'Larissa', 39.639, 22.419, 'audi_etron_55_2020', 22, 12000, .91, 0.78, 'Κάμπος. Ευθεία. Τα λέμε στο τέλος.', 'The plain. A straight. See you at the end.'),
    ('Ο Άρης, ο βασιλιάς της Συγγρού', 'Aris, the king of Syngrou', 'Αθήνα', 'Athens', 37.955, 23.713, 'audi_tt_2008', 26, 20000, .96, 0.52, 'Σε περιμένω εδώ και χρόνια.', 'I have been waiting for you for years.')]


def main():
    grid = pyproj.Transformer.from_pipeline('+proj=pipeline +step +proj=unitconvert +xy_in=deg +xy_out=rad +step +proj=tmerc +lat_0=0 +lon_0=24 +k=0.9996 +x_0=500000 +y_0=0 +ellps=GRS80')

    def place(latitude, longitude):
        e, n = grid.transform(longitude, latitude)
        return round(e - 500000), round(4250000 - n)
    lines = ['// Made by tools/build_sights.py', 'const Sight kSights[] = {']
    for greek, english, latitude, longitude, reach, text, text_english in SIGHTS:
        lines.append('    {"%s", "%s", %d, %d, %d,\n     "%s",\n     "%s"},' % (greek, english, *place(latitude, longitude), reach, text, text_english))
    lines += ['};', 'const Island kIslands[] = {']
    for greek, english, latitude, longitude, reach in ISLANDS:
        lines.append('    {"%s", "%s", %d, %d, %d},' % (greek, english, *place(latitude, longitude), reach))
    lines += ['};', 'const BarnFind kBarns[] = {']
    for greek, english, latitude, longitude, car, paint, left, text, text_english in BARNS:
        lines.append('    {"%s", "%s", %d, %d, "%s", %d, %.2ff,\n     "%s",\n     "%s"},' % (greek, english, *place(latitude, longitude), car, paint, left, text, text_english))
    lines += ['};', 'const Legend kLegends[] = {']
    for name, name_english, town, town_english, latitude, longitude, car, level, money, skill, tuned, text, text_english in LEGENDS:
        lines.append('    {"%s", "%s", "%s", "%s", %d, %d, "%s", %d, %d, %.2ff, %.2ff,\n     "%s",\n     "%s"},' % (name, name_english, town, town_english, *place(latitude, longitude), car, level, money, skill, tuned, text, text_english))
    with open(os.path.join(ROOT, 'src', 'activities', 'Sights.inc'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines + ['};', '']))
    print(len(SIGHTS), 'sights,', len(ISLANDS), 'islands,', len(BARNS), 'forgotten cars,', len(LEGENDS), 'legends')


if __name__ == '__main__':
    main()
