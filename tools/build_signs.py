"""Draws the names above the shops: one channel, 4 columns, 40 rows. The kind of shop decides what is seen behind its window.
usage: build_signs.py <folder with fonts>      writes assets/textures/shopsigns.png and shaders/shops.hlsli"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
W, H, COLUMNS, ROWS = 1024, 102, 4, 40
GOODS, FOOD, CLOTHES, BOOKS, OFFICE, EMPTY = range(6)
SIGNS = [
    ('ΦΑΡΜΑΚΕΙΟ', '', GOODS), ('ΑΡΤΟΠΟΙΕΙΟ', 'ζεστό ψωμί - κουλούρια', GOODS), ('ΖΑΧΑΡΟΠΛΑΣΤΕΙΟ', '', FOOD), ('ΚΑΦΕ', '', FOOD),
    ('ΚΑΦΕΚΟΠΤΕΙΟ', 'από το 1958', FOOD), ('ΒΙΒΛΙΟΠΩΛΕΙΟ', '', BOOKS), ('ΧΑΡΤΙΚΑ', 'σχολικά - γραφική ύλη', BOOKS), ('ΥΠΟΔΗΜΑΤΑ', '', GOODS),
    ('ΚΟΜΜΩΤΗΡΙΟ', 'ανδρικό - γυναικείο', OFFICE), ('ΟΠΤΙΚΑ', '', GOODS), ('ΑΝΘΟΠΩΛΕΙΟ', '', GOODS), ('ΚΡΕΟΠΩΛΕΙΟ', 'ντόπια κρέατα', GOODS),
    ('ΟΠΩΡΟΠΩΛΕΙΟ', '', GOODS), ('ΙΧΘΥΟΠΩΛΕΙΟ', 'φρέσκα ψάρια', GOODS), ('ΤΑΒΕΡΝΑ', 'Η Καλή Παρέα', FOOD), ('ΨΗΣΤΑΡΙΑ', '', FOOD),
    ('ΣΟΥΒΛΑΚΙ', '', FOOD), ('ΕΣΤΙΑΤΟΡΙΟ', '', FOOD), ('ΟΥΖΕΡΙ', 'Το Στέκι', FOOD), ('MINI MARKET', '', GOODS),
    ('ΠΑΝΤΟΠΩΛΕΙΟ', '', GOODS), ('ΚΑΒΑ - ΠΟΤΑ', '', GOODS), ('ΨΙΛΙΚΑ - ΤΥΠΟΣ', '', BOOKS), ('ΣΙΔΗΡΙΚΑ', 'εργαλεία', GOODS),
    ('ΧΡΩΜΑΤΑ', '', GOODS), ('ΗΛΕΚΤΡΙΚΑ', '', GOODS), ('ΥΔΡΑΥΛΙΚΑ', 'είδη υγιεινής', GOODS), ('ΚΛΕΙΔΙΑ', '', GOODS),
    ('ΡΟΛΟΓΙΑ', '', GOODS), ('ΚΟΣΜΗΜΑΤΑ', '', GOODS), ('ΕΝΔΥΜΑΤΑ', '', CLOTHES), ('ΠΑΙΔΙΚΑ', '', CLOTHES),
    ('ΥΦΑΣΜΑΤΑ', '', CLOTHES), ('ΛΕΥΚΑ ΕΙΔΗ', '', CLOTHES), ('ΕΠΙΠΛΑ', '', OFFICE), ('ΦΩΤΙΣΤΙΚΑ', '', GOODS),
    ('ΚΟΥΡΤΙΝΕΣ', '', CLOTHES), ('ΚΑΘΑΡΙΣΤΗΡΙΟ', '', CLOTHES), ('ΦΩΤΟΓΡΑΦΕΙΟ', '', OFFICE), ('ΤΑΞΙΔΙΑ', 'εισιτήρια', OFFICE),
    ('TRAVEL', '', OFFICE), ('RENT A CAR', '', OFFICE), ('ΑΣΦΑΛΕΙΕΣ', '', OFFICE), ('ΣΥΜΒΟΛΑΙΟΓΡΑΦΕΙΟ', '', OFFICE),
    ('ΚΤΗΜΑΤΟΜΕΣΙΤΙΚΟ', '', OFFICE), ('ΦΡΟΝΤΙΣΤΗΡΙΟ', '', OFFICE), ('ΞΕΝΕΣ ΓΛΩΣΣΕΣ', '', OFFICE), ('ΟΔΟΝΤΙΑΤΡΕΙΟ', '', OFFICE),
    ('PET SHOP', '', GOODS), ('ΠΟΔΗΛΑΤΑ', '', GOODS), ('ΑΝΤΑΛΛΑΚΤΙΚΑ', 'αυτοκινήτων', GOODS), ('ΕΛΑΣΤΙΚΑ', 'ζυγοστάθμιση', GOODS),
    ('ΣΥΝΕΡΓΕΙΟ', '', OFFICE), ('BAR', '', FOOD), ('CAFE - SNACK', '', FOOD), ('ΠΙΤΣΑ', '', FOOD),
    ('ΓΑΛΑΚΤΟΠΩΛΕΙΟ', '', GOODS), ('ΜΕΛΙ - ΒΟΤΑΝΑ', '', GOODS), ('ΞΗΡΟΙ ΚΑΡΠΟΙ', '', GOODS), ('ΠΑΓΩΤΑ', '', FOOD),
    ('SOUVENIR', '', GOODS), ('ΚΕΡΑΜΙΚΑ', '', GOODS), ('ΔΕΡΜΑΤΙΝΑ', '', CLOTHES), ('ΚΑΛΛΥΝΤΙΚΑ', '', GOODS),
    ('ΑΡΩΜΑΤΑ', '', GOODS), ('ΓΥΜΝΑΣΤΗΡΙΟ', '', OFFICE), ('ΩΔΕΙΟ', '', OFFICE), ('ΜΟΥΣΙΚΑ ΟΡΓΑΝΑ', '', GOODS),
    ('ΔΙΣΚΟΙ', '', BOOKS), ('ΠΑΙΧΝΙΔΙΑ', '', BOOKS), ('ΚΙΝΗΤΑ', 'αξεσουάρ - επισκευές', OFFICE), ('ΥΠΟΛΟΓΙΣΤΕΣ', '', OFFICE),
    ('ΦΩΤΟΤΥΠΙΕΣ', '', OFFICE), ('ΕΝΟΙΚΙΑΖΕΤΑΙ', '', EMPTY), ('ΕΙΔΗ ΔΩΡΩΝ', '', GOODS), ('ΝΥΦΙΚΑ', '', CLOTHES),
    ('ΡΑΦΕΙΟ', '', CLOTHES), ('ΚΟΡΝΙΖΕΣ', '', OFFICE), ('ΑΝΤΙΚΕΣ', '', GOODS), ('ΜΕΖΕΔΟΠΩΛΕΙΟ', '', FOOD),
    ('Φούρνος του Γιάννη', '', GOODS), ('Το Πέτρινο', 'ταβέρνα', FOOD), ('Η Γωνιά', 'καφέ', FOOD), ('Ο Μύλος', 'αρτοζαχαροπλαστείο', FOOD),
    ('ΑΦΟΙ ΝΙΚΟΛΑΟΥ', 'οικοδομικά υλικά', GOODS), ('Μπουγάτσα', 'Θεσσαλονίκης', FOOD), ('ΚΡΕΠΕΡΙ', '', FOOD), ('Σουβλατζίδικο', 'Ο Κώστας', FOOD),
    ('ΨΑΡΟΤΑΒΕΡΝΑ', 'Το Κύμα', FOOD), ('ΚΑΦΕΝΕΙΟ', '', FOOD), ('ΤΥΡΟΚΟΜΙΚΑ', 'παραδοσιακά προϊόντα', GOODS), ('ΑΛΛΑΝΤΙΚΑ', '', GOODS),
    ('ΟΙΝΟΠΩΛΕΙΟ', 'χύμα κρασί', GOODS), ('ΕΛΑΙΟΤΡΙΒΕΙΟ', 'αγνό παρθένο ελαιόλαδο', GOODS), ('ΒΙΟΛΟΓΙΚΑ', '', GOODS), ('ΜΑΝΑΒΙΚΟ', 'της γειτονιάς', GOODS),
    ('ΛΟΓΙΣΤΙΚΟ ΓΡΑΦΕΙΟ', '', OFFICE), ('ΔΙΚΗΓΟΡΟΣ', '', OFFICE), ('ΤΕΧΝΙΚΟ ΓΡΑΦΕΙΟ', 'μελέτες - άδειες', OFFICE), ('ΙΑΤΡΕΙΟ', '', OFFICE),
    ('ΦΥΣΙΚΟΘΕΡΑΠΕΙΑ', '', OFFICE), ('ΚΤΗΝΙΑΤΡΕΙΟ', '', OFFICE), ('ΣΧΟΛΗ ΟΔΗΓΩΝ', '', OFFICE), ('ΤΑΧΥΔΡΟΜΙΚΑ', '', OFFICE),
    ('Nails & Beauty', '', OFFICE), ('BARBER SHOP', '', OFFICE), ('Hair Studio', '', OFFICE), ('TATTOO', '', OFFICE),
    ('SECOND HAND', '', CLOTHES), ('FASHION', '', CLOTHES), ('ΑΝΔΡΙΚΑ', '', CLOTHES), ('ΕΣΩΡΟΥΧΑ', '', CLOTHES),
    ('ΤΣΑΝΤΕΣ', '', CLOTHES), ('ΑΘΛΗΤΙΚΑ', '', CLOTHES), ('ΣΤΡΩΜΑΤΑ', '', OFFICE), ('ΚΟΥΖΙΝΕΣ', '', OFFICE),
    ('ΑΛΟΥΜΙΝΙΑ', 'κουφώματα', OFFICE), ('ΤΕΝΤΕΣ', '', OFFICE), ('ΤΖΑΜΙΑ - ΚΑΘΡΕΦΤΕΣ', '', OFFICE), ('ΜΑΡΜΑΡΑ', '', OFFICE),
    ('ΠΛΑΚΑΚΙΑ', 'είδη υγιεινής', OFFICE), ('ΚΛΙΜΑΤΙΣΜΟΣ', 'ψύξη - θέρμανση', OFFICE), ('ΗΛΙΑΚΟΙ', '', GOODS), ('ΓΕΩΠΟΝΙΚΑ', 'λιπάσματα - σπόροι', GOODS),
    ('ΖΩΟΤΡΟΦΕΣ', '', GOODS), ('ΚΥΝΗΓΕΤΙΚΑ', 'αλιευτικά', GOODS), ('ΜΟΤΟΣΙΚΛΕΤΕΣ', '', OFFICE), ('ΜΠΑΤΑΡΙΕΣ', 'αυτοκινήτων', GOODS),
    ('ΦΑΝΟΠΟΙΕΙΟ', 'βαφές', OFFICE), ('CAR WASH', '', OFFICE), ('ΗΛΕΚΤΡΟΛΟΓΟΣ', 'αυτοκινήτων', OFFICE), ('ΕΞΑΤΜΙΣΕΙΣ', '', OFFICE),
    ('CAFFE', '', FOOD), ('Coffee to go', '', FOOD), ('ESPRESSO', '', FOOD), ('WINE BAR', '', FOOD),
    ('ΤΣΙΠΟΥΡΑΔΙΚΟ', '', FOOD), ('ΜΑΓΕΙΡΕΙΟ', 'σπιτικό φαγητό', FOOD), ('ΟΒΕΛΙΣΤΗΡΙΟ', '', FOOD), ('ΛΟΥΚΟΥΜΑΔΕΣ', '', FOOD),
    ('PASTA & PIZZA', '', FOOD), ('BURGER', '', FOOD), ('GELATO', '', FOOD), ('ΚΟΤΟΠΟΥΛΑ', 'στα κάρβουνα', FOOD),
    ('ΠΕΡΙΠΤΕΡΟ', '', BOOKS), ('ΚΟΜΙΚΣ', '', BOOKS), ('ΕΚΔΟΣΕΙΣ', '', BOOKS), ('ΔΩΡΑ - ΜΠΙΖΟΥ', '', GOODS),
    ('ΠΩΛΕΙΤΑΙ', '', EMPTY), ('ΕΝΟΙΚΙΑΖΕΤΑΙ', 'κατάστημα', EMPTY), ('ΓΑΛΑΖΙΟ ΚΥΜΑ', 'εστιατόριο', FOOD), ('Η ΑΚΡΟΓΙΑΛΙΑ', 'ψαροταβέρνα', FOOD),
    ('ΦΑΡΜΑΚΕΙΟ', 'ομοιοπαθητικά', GOODS), ('ΖΕΣΤΟ ΨΩΜΙ', '', GOODS), ('SUPER MARKET', '', GOODS), ('ΚΡΕΑΤΑΓΟΡΑ', '', GOODS),
    ('ΟΡΘΟΠΕΔΙΚΑ', '', GOODS), ('ΑΚΟΥΣΤΙΚΑ', '', OFFICE), ('ΜΑΛΛΙΑ - ΚΛΩΣΤΕΣ', '', CLOTHES), ('ΠΑΡΑΔΟΣΙΑΚΑ', 'προϊόντα τόπου', GOODS)]
FACES = [('Commissioner.ttf', 800), ('FiraSansCondensed-Bold.ttf', 0), ('GFSDidot-Regular.ttf', 0), ('Comfortaa.ttf', 700), ('Arima.ttf', 700), ('Jura.ttf', 700),
         ('Alegreya.ttf', 800), ('AdventPro.ttf', 700), ('Commissioner.ttf', 500), ('Syne.ttf', 700)]
HAND = ('Mansalva-Regular.ttf', 0)


def face(folder, which, size):
    f = ImageFont.truetype(os.path.join(folder, which[0]), size)
    if which[1]:
        axes = f.get_variation_axes()
        names = [a['name'] if isinstance(a['name'], str) else a['name'].decode() for a in axes]
        f.set_variation_by_axes([which[1] if n.lower().startswith('weight') else a['default'] for n, a in zip(names, axes)])
    return f


def fitted(folder, which, text, width, height):
    size = int(height * 1.35)
    while True:
        f = face(folder, which, size)
        box = f.getbbox(text)
        if box[2] - box[0] <= width and box[3] - box[1] <= height or size < 14:
            return f, box
        size -= 2


def main():
    folder = sys.argv[1]
    im = Image.new('L', (W * COLUMNS, H * ROWS + 16), 0)
    d = ImageDraw.Draw(im)
    assert len(SIGNS) == COLUMNS * ROWS, len(SIGNS)
    for i, (name, small, _) in enumerate(SIGNS):
        x, y = i % COLUMNS * W, i // COLUMNS * H
        lower = name != name.upper()
        which = HAND if lower and i % 3 else FACES[(i * 7 + i // 9) % len(FACES)]
        beside = small and i % 2 == 0
        f, box = fitted(folder, which, name, W * (0.56 if beside else 0.90), H * (0.78 if beside or not small else 0.52))
        w, h = box[2] - box[0], box[3] - box[1]
        if not small:
            d.text((x + (W - w) / 2 - box[0], y + (H - h) / 2 - box[1]), name, 255, f)
            continue
        g, b2 = fitted(folder, FACES[8], small, W * (0.30 if beside else 0.7), H * (0.36 if beside else 0.24))
        w2, h2 = b2[2] - b2[0], b2[3] - b2[1]
        if beside:
            left = x + (W - w - w2 - 46) / 2
            d.text((left - box[0], y + (H - h) / 2 - box[1]), name, 255, f)
            d.rectangle((left + w + 22, y + H * 0.24, left + w + 24, y + H * 0.76), 190)
            d.text((left + w + 46 - b2[0], y + (H - h2) / 2 - b2[1]), small, 235, g)
        else:
            d.text((x + (W - w) / 2 - box[0], y + H * 0.38 - h / 2 - box[1]), name, 255, f)
            d.text((x + (W - w2) / 2 - b2[0], y + H * 0.82 - h2 / 2 - b2[1]), small, 235, g)
    im.save(os.path.join(ROOT, 'assets', 'textures', 'shopsigns.png'))
    text = '// Written by tools/build_signs.py\nstatic const float2 kSignCell = float2(%.8f, %.8f); // of the picture with the names\n' % (1 / COLUMNS, H / im.height)
    text += 'static const uint kSignColumns = %d, kSigns = %d;\n// What each shop sells: 0 goods, 1 food and drink, 2 clothes, 3 books, 4 office, 5 empty\nstatic const uint kSells[%d] = {%s};\n' % (
        COLUMNS, len(SIGNS), len(SIGNS), ', '.join(str(s[2]) for s in SIGNS))
    open(os.path.join(ROOT, 'shaders', 'shops.hlsli'), 'w').write(text)


main()
