"""Writes game/data/cars/<name>/car.ini for the cars that can be bought besides the BMW M4, and the price list game/data/cars/cars.ini.
Masses, engines, gears and performance are the usual published figures of these models (rounded, from memory of data sheets, not measured);
prices are typical for the Greek market. Springs, dampers, tyres follow from the kind of car. Sizes come from the 3D models (traffic.bin).
usage: build_carspecs.py [results of --test: out file cars.json]   with results the efficiency of the gears is adjusted to the published 0-100 km/h"""
import json
import os
import struct
import sys

import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
OUT = os.path.join(ROOT, 'game', 'data', 'cars')
CITY, FAMILY, SPORT, OFFROAD = range(4)
# grip of the tyres, frequency of the springs (Hz), share of the anti-roll bars, height of the centre of mass / height of the car, steering ratio
KIND = [(0.98, 1.30, 0.25, 0.360, 15.8), (1.02, 1.32, 0.32, 0.355, 15.2), (1.10, 1.55, 0.42, 0.345, 14.4), (0.90, 1.25, 0.18, 0.395, 18.5)]
CARS = {
    # model in traffic.bin, title, year, price, category (el, en), kind, kg, front share, share of the front axle in the drive, litres (kWh), Nm, rpm from, to, PS, rpm, limit, turbo, cylinders, cm3, gears, final,
    # tyre as delivered, Cd x A, 0-100, top speed, tank, text el, en
    'citroen_c3_2005': ('Citroen C3', 'Citroën C3 1.4i', 2005, 3200, ('Μικρό', 'Small'), CITY, 1035, 0.62, 1, 118, 3200, 3300, 73, 5400, 6300, 0, 4, 1360, (3.417, 1.810, 1.276, 0.975, 0.767), 4.29, '175/65R14', 0.66, 14.2, 168, 45),
    'nissan_micra_2014': ('Nissan Micra', 'Nissan Micra 1.2', 2014, 7900, ('Μικρό', 'Small'), CITY, 965, 0.62, 1, 110, 4000, 4100, 80, 6000, 6600, 0, 3, 1198, (3.727, 2.048, 1.393, 1.097, 0.892), 4.07, '165/70R14', 0.69, 13.7, 170, 41),
    'audi_a2_2002': ('Audi A2', 'Audi A2 1.4', 2002, 4500, ('Μικρό', 'Small'), CITY, 895, 0.61, 1, 126, 3800, 3900, 75, 5000, 6200, 0, 4, 1390, (3.455, 1.955, 1.281, 0.927, 0.740), 3.88, '155/65R15', 0.60, 12.3, 173, 42),
    'vw_new_beetle_2001': ('VW New Beetle', 'VW New Beetle 2.0', 2001, 4900, ('Κλασικό', 'Classic'), FAMILY, 1230, 0.62, 1, 172, 2400, 3200, 115, 5200, 6300, 0, 4, 1984, (3.778, 2.118, 1.360, 1.029, 0.837), 4.24, '205/55R16', 0.80, 10.9, 185, 55),
    'mini_cooper_s_2015': ('Mini Cooper S', 'MINI Cooper S', 2015, 17900, ('Σπορ', 'Sporty'), SPORT, 1175, 0.63, 1, 280, 1250, 4750, 192, 5000, 6500, 1, 4, 1998, (4.459, 2.508, 1.556, 1.142, 0.851, 0.672), 3.50, '205/45R17', 0.65, 6.7, 233, 44),
    'mini_cooper_s_2021': ('Mini Cooper S 2021', 'MINI Cooper S', 2021, 28900, ('Σπορ', 'Sporty'), SPORT, 1210, 0.63, 1, 280, 1350, 4200, 178, 5000, 6500, 1, 4, 1998, (4.154, 2.450, 1.557, 1.084, 0.816, 0.653, 0.535), 3.90, '205/45R17', 0.65, 6.8, 233, 44),
    'seat_leon_fr_2015': ('Seat Leon', 'SEAT León SC FR 1.4 TSI', 2015, 13900, ('Μεσαίο', 'Compact'), SPORT, 1210, 0.61, 1, 250, 1500, 3500, 150, 5000, 6300, 1, 4, 1395, (3.765, 2.273, 1.531, 1.122, 0.855, 0.691, 0.578), 4.44, '225/45R17', 0.65, 8.0, 215, 50),
    'bmw_218i_gran_tourer_2016': ('BMW 2 Series Gran Tourer', 'BMW 218i Gran Tourer', 2016, 16900, ('Οικογενειακό', 'Family'), FAMILY, 1395, 0.57, 1, 220, 1250, 4300, 136, 4400, 6300, 1, 3, 1499, (4.459, 2.508, 1.556, 1.142, 0.851, 0.672), 3.68, '205/60R16', 0.75, 9.8, 205, 51),
    'audi_tt_2008': ('Audi TT', 'Audi TT 2.0 TFSI', 2008, 13500, ('Κουπέ', 'Coupé'), SPORT, 1280, 0.59, 1, 280, 1800, 5000, 200, 5100, 6700, 1, 4, 1984, (3.462, 2.150, 1.464, 1.079, 0.850, 0.690), 4.06, '225/55R16', 0.62, 6.4, 240, 55),
    'kia_niro_hybrid_2020': ('Kia Niro', 'Kia Niro 1.6 Hybrid', 2020, 21500, ('SUV', 'SUV'), FAMILY, 1430, 0.60, 1, 265, 1000, 2400, 141, 5700, 6300, 0, 4, 1580, (3.867, 2.217, 1.371, 0.930, 0.956 * 0.80, 0.767 * 0.80), 4.44, '205/60R16', 0.68, 11.3, 162, 45),
    'mercedes_c200_coupe_2017': ('Mercedes C-Class Coupe', 'Mercedes-Benz C 200 Coupé', 2017, 29900, ('Κουπέ', 'Coupé'), FAMILY, 1475, 0.53, 0, 300, 1200, 4000, 184, 5500, 6300, 1, 4, 1991, (5.354, 3.243, 2.252, 1.636, 1.211, 1.000, 0.865, 0.717, 0.601), 3.07, '225/50R17', 0.57, 7.3, 235, 66),
    'nissan_patrol_1995': ('Nissan Patrol', 'Nissan Patrol GR 4.2', 1995, 14500, ('Τζιπ', 'Off-road'), OFFROAD, 2080, 0.52, 0.5, 325, 2800, 2900, 170, 4200, 4800, 0, 6, 4169, (2.784, 1.544, 1.000, 0.694), 4.375, '265/70R16', 1.30, 14.8, 165, 95),
    'jeep_wrangler_rubicon_2003': ('Jeep Wrangler', 'Jeep Wrangler Rubicon 4.0', 2003, 19900, ('Τζιπ', 'Off-road'), OFFROAD, 1640, 0.53, 0.5, 301, 2800, 3200, 177, 4600, 5400, 0, 6, 3964, (2.804, 1.531, 1.000, 0.690), 4.11, '245/75R16', 1.35, 11.0, 172, 72),
    'tesla_model_3_2021': ('Tesla Model 3', 'Tesla Model 3 Standard Range Plus', 2021, 27900, ('Ηλεκτρικό', 'Electric'), SPORT, 1745, 0.47, 0, 375, 0, 5200, 283, 5400, 17500, 2, 0, 0, (1.0,), 9.04, '235/45R18', 0.51, 5.6, 225, 55),
    'audi_etron_55_2020': ('Audi e-tron', 'Audi e-tron 55 quattro', 2020, 44900, ('Ηλεκτρικό', 'Electric'), FAMILY, 2490, 0.50, 0.42, 664, 0, 4300, 408, 4400, 16500, 2, 0, 0, (1.0,), 9.15, '255/50R20', 0.73, 5.7, 200, 86),
}
# The player wants faster cars than the real ones: a quarter to a half more power and torque, longer upper gears, no speed limiters. km/h that every car reaches:
FASTER = 1.25


def faster(name):  # the weak ones get half as much again, the electric ones need it for the longer gear
    return 1 if name == 'scania_r730_2014' else 1.50 if CARS[name][12] < 120 else 1.42 if CARS[name][15] == 2 else FASTER


TOP = {'citroen_c3_2005': 230, 'nissan_micra_2014': 235, 'audi_a2_2002': 235, 'vw_new_beetle_2001': 255, 'mini_cooper_s_2015': 310, 'mini_cooper_s_2021': 310, 'seat_leon_fr_2015': 290, 'bmw_218i_gran_tourer_2016': 275, 'audi_tt_2008': 320, 'kia_niro_hybrid_2020': 235,
       'mercedes_c200_coupe_2017': 315, 'nissan_patrol_1995': 220, 'jeep_wrangler_rubicon_2003': 225, 'tesla_model_3_2021': 310, 'audi_etron_55_2020': 290, 'bmw_m3_e46_2003': 330, 'bmw_m4_competition_2022': 375, 'nissan_skyline_gtr_r34_1999': 345, 'mitsubishi_lancer_evo_ix_2006': 330, 'toyota_supra_a80_1997': 340, 'smart_fortwo_brabus_2004': 225, 'scania_r730_2014': 172}
CARS['bmw_m3_e46_2003'] = ('', 'BMW M3 (E46)', 2003, 36500, ('Σπορ', 'Sports'), SPORT, 1495, 0.503, 0, 365, 4700, 5100, 343, 7900, 8000, 0, 6, 3246, (4.227, 2.528, 1.669, 1.226, 1.000, 0.828), 3.62, '225/45R18', 0.69, 5.2, 250, 63)
CARS['nissan_skyline_gtr_r34_1999'] = ('', 'Nissan Skyline GT-R (R34)', 2000, 94000, ('Σούπερ σπορ', 'High performance'), SPORT, 1560, 0.553, 0.05, 392, 3600, 5200, 280, 6800, 8200, 1, 6, 2568, (3.827, 2.360, 1.685, 1.312, 1.000, 0.793), 3.545, '245/40R18', 0.70, 4.9, 250, 65)
CARS['mitsubishi_lancer_evo_ix_2006'] = ('', 'Mitsubishi Lancer Evolution IX', 2006, 46500, ('Σούπερ σπορ', 'High performance'), SPORT, 1410, 0.590, 0.45, 355, 3200, 5200, 286, 6500, 7600, 1, 4, 1997, (2.909, 1.944, 1.434, 1.100, 0.868, 0.693), 4.583, '235/45R17', 0.76, 5.7, 250, 55)
CARS['smart_fortwo_brabus_2004'] = ('', 'Smart fortwo Brabus', 2004, 5900, ('Μικρό', 'Small'), CITY, 740, 0.42, 0, 110, 2500, 4500, 75, 5250, 6200, 1, 3, 698, (3.990, 2.896, 2.081, 1.382, 1.001, 0.721), 3.56, '195/50R15', 0.74, 12.3, 150, 33)
CARS['toyota_supra_a80_1997'] = ('', 'Toyota Supra Twin Turbo (A80)', 1997, 79000, ('Σούπερ σπορ', 'High performance'), SPORT, 1530, 0.53, 0, 440, 3600, 5000, 330, 5600, 7100, 1, 6, 2997, (3.827, 2.360, 1.685, 1.312, 1.000, 0.793), 3.266, '255/40R17', 0.66, 4.9, 250, 70)
CARS['scania_r730_2014'] = ('', 'Scania R 730 V8', 2014, 89000, ('Φορτηγό', 'Lorry'), OFFROAD, 7900, 0.66, 0, 3500, 1000, 1400, 730, 1900, 2400, 1, 8, 16353, (9.16, 7.19, 5.82, 4.63, 3.75, 3.02, 2.44, 1.92, 1.55, 1.24, 1.00, 0.80), 2.59, '315/70R22.5', 7.0, 14.1, 172, 700)
POPS = {'toyota_supra_a80_1997': 3, 'nissan_skyline_gtr_r34_1999': 2, 'mitsubishi_lancer_evo_ix_2006': 2}  # petrol that burns in the exhaust, from the factory
LAUNCH = ('nissan_skyline_gtr_r34_1999', 'mitsubishi_lancer_evo_ix_2006')  # starts with much engine speed, all four wheels pull
GRAVITY = {'scania_r730_2014': 0.190, 'smart_fortwo_brabus_2004': 0.325}  # its engine lies low in the back
MOST = {'nissan_skyline_gtr_r34_1999': 0.50, 'mitsubishi_lancer_evo_ix_2006': 0.55}  # share of the front axle when the rear wheels slip (ATTESA E-TS)
# cars with a detailed model of their own are not in traffic.bin: how often, front wheel, rear wheel, radius, lowest and highest corner
OWN = {'scania_r730_2014': (0, 1.0825, 0.506, -1.875, 0.9245, 0.506, 1.875, 0.506, -1.250, 0.19, -3.345, 1.250, 3.760, 2.850) + (0,) * 9,
       'smart_fortwo_brabus_2004': (0, 0.636, 0.2868, -0.906, 0.635, 0.2868, 0.906, 0.2868, -0.762, 0.148, -1.289, 0.762, 1.560, 1.270) + (0,) * 9,
       'mitsubishi_lancer_evo_ix_2006': (0, 0.7545, 0.3217, -1.3125, 0.7545, 0.3217, 1.3125, 0.3217, -0.887, 0.13, -2.231, 0.887, 1.473, 2.240) + (0,) * 9,
       'toyota_supra_a80_1997': (0, 0.7405, 0.3217, -1.275, 0.7345, 0.3179, 1.275, 0.3217, -0.905, 0.142, -2.226, 0.905, 1.286, 2.280) + (0,) * 9,
       'bmw_m3_e46_2003': (0, 0.734, 0.330, -1.3655, 0.737, 0.3306, 1.3655, 0.3300, -0.890, 0.14, -2.135, 0.890, 1.370, 2.362) + (0,) * 9,
       'nissan_skyline_gtr_r34_1999': (0, 0.7385, 0.3266, -1.3325, 0.7425, 0.3266, 1.3325, 0.3266, -0.893, 0.13, -2.250, 0.893, 1.331, 2.335) + (0,) * 9}
WORDS = {
    'scania_r730_2014': ('Φορτηγό με V8 16,4 λίτρων και 12 ταχύτητες. Παίρνει 75 δικά του κομμάτια: μπάρες, προβολείς, εξατμίσεις, τρομπέτες, σχέδια.', 'A lorry with a 16.4-litre V8 and 12 gears. It takes 75 parts of its own: bars, lamps, stacks, trumpets, graphics.'),
    'toyota_supra_a80_1997': ('Ο θρύλος της Toyota: 2JZ-GTE τριών λίτρων με δύο turbo, κίνηση πίσω, έξι ταχύτητες. Αντέχει τεράστια δύναμη.', 'The legend of Toyota: the three-litre 2JZ-GTE with two turbochargers, rear-wheel drive, six gears. It takes enormous power.'),
    'nissan_skyline_gtr_r34_1999': ('Ο θρύλος από την Ιαπωνία: RB26 με δύο turbo, τετρακίνηση ATTESA, τιμόνι δεξιά όπως το αληθινό.', 'The legend from Japan: RB26 with two turbochargers, ATTESA four-wheel drive, its wheel on the right like the real one.'),
    'mitsubishi_lancer_evo_ix_2006': ('Ο θρύλος των ράλι: 4G63 δύο λίτρων με turbo, τετρακίνηση, τέσσερις πόρτες, μεγάλη αεροτομή.', 'The legend of the rallies: the two-litre 4G63 with its turbo, four-wheel drive, four doors, a large wing.'),
    'smart_fortwo_brabus_2004': ('Δύο θέσεις, κινητήρας πίσω. Παίρνει κιτ BRABUS, ηχεία παντού, νέον και κινητήρα μοτοσικλέτας.', 'Two seats, the engine in the back. It takes a BRABUS kit, loudspeakers everywhere, neon and the engine of a motorcycle.'),
    'bmw_m3_e46_2003': ('Εξακύλινδρος χωρίς turbo που ανεβάζει 8.000 στροφές. Πόρτες, καπό και πορτμπαγκάζ ανοίγουν.', 'A straight six without a turbo that revs to 8,000. Its doors, hood and trunk open.'),
    'citroen_c3_2005': ('Οικονομικό και μαλακό. Καλή αρχή για λίγα χρήματα.', 'Cheap to run and soft. A good start for little money.'),
    'nissan_micra_2014': ('Ελαφρύ και ευέλικτο μέσα στην πόλη.', 'Light and nimble in the city.'),
    'audi_a2_2002': ('Αμάξωμα από αλουμίνιο, λιγότερο από 900 κιλά.', 'Aluminium body, less than 900 kilos.'),
    'vw_new_beetle_2001': ('Ο σύγχρονος σκαραβαίος, με δίλιτρο κινητήρα.', 'The modern Beetle with a two-litre engine.'),
    'mini_cooper_s_2015': ('Μικρό, γρήγορο, στρίβει σαν καρτ.', 'Small, quick, turns like a go-kart.'),
    'mini_cooper_s_2021': ('Η ανανεωμένη έκδοση με κιβώτιο διπλού συμπλέκτη.', 'The newer version with a dual-clutch gearbox.'),
    'seat_leon_fr_2015': ('Τρίπορτο με σπορ ανάρτηση και 150 άλογα.', 'Three doors, sports suspension, 150 horsepower.'),
    'bmw_218i_gran_tourer_2016': ('Πολυμορφικό της BMW με επτά θέσεις.', 'BMW people carrier with seven seats.'),
    'audi_tt_2008': ('Χαμηλό κουπέ με 200 άλογα και S tronic.', 'Low coupé with 200 horsepower and S tronic.'),
    'kia_niro_hybrid_2020': ('Υβριδικό που καίει πολύ λίγο.', 'A hybrid that burns very little.'),
    'mercedes_c200_coupe_2017': ('Άνετο κουπέ με κίνηση στους πίσω τροχούς.', 'Comfortable coupé with rear-wheel drive.'),
    'nissan_patrol_1995': ('Βαρύ τζιπ με εξακύλινδρο 4.2 και κίνηση σε όλους τους τροχούς.', 'Heavy off-roader with a 4.2 straight six and four-wheel drive.'),
    'jeep_wrangler_rubicon_2003': ('Για χωματόδρομους και βουνά. Στην άσφαλτο γέρνει.', 'For dirt roads and mountains. It leans on asphalt.'),
    'tesla_model_3_2021': ('Όλη η ροπή αμέσως, χωρίς θόρυβο κινητήρα.', 'All of its torque at once, without engine noise.'),
    'audi_etron_55_2020': ('Μεγάλο ηλεκτρικό SUV με δύο κινητήρες.', 'Large electric SUV with two motors.'),
}
M4 = ('bmw_m4_competition_2022', 'BMW M4 Competition', 2022, 98500, ('Σούπερ σπορ', 'High performance'), 640, 812, 1725, 3.9, 250, 59, 'RWD',
      ('Ο εξακύλινδρος της BMW M με δύο turbo. Το πιο λεπτομερές αυτοκίνητο του παιχνιδιού.', 'The straight six of BMW M with two turbochargers. The most detailed car of the game.'))


def models():
    b = open(os.path.join(ROOT, 'game', 'data', 'props', 'traffic.bin'), 'rb').read()
    n = struct.unpack('<I', b[:4])[0]
    out = {}
    for i in range(n):
        q = b[8 + i * 140:8 + (i + 1) * 140]
        out[q[:48].split(b'\0')[0].decode()] = np.array(struct.unpack('<23f', q[48:140]))
    return out


def tyre_radius(t):
    w, rest = t.split('/')
    s, r = rest.split('R')
    return (float(w) * float(s) / 100 + float(r) * 25.4 / 2) / 1000, float(w) / 1000, float(r) * 0.0254 / 2


def v_radius(name, geometry):
    return (OWN[name] if name in OWN else geometry[CARS[name][0]])[7]


def build(name, geometry, tuned):
    (model, title, year, price, category, kind, kerb, front, drive, torque, low, high, ps, ps_rpm, limit, turbo, cylinders, cm3, gears, final, tyre, cda, t100, top, tank) = CARS[name]
    torque, ps, gears = torque * faster(name), ps * faster(name), list(gears)
    longer = TOP[name] / top * 1.03
    if len(gears) > 1:
        wheel = v_radius(name, geometry)
        revs = [top / 3.6 / wheel * g * final * wheel / tyre_radius(tyre)[0] * 30 / np.pi for g in gears]  # at the old top speed
        best = min(range(len(gears)), key=lambda i: abs(np.log(revs[i] / ps_rpm)))
        gears = [g / longer ** min(i / best, 1) for i, g in enumerate(gears)]
    else:
        final /= longer
    cda *= 0.62
    top = TOP[name]
    v = OWN[name] if name in OWN else geometry[model]
    base = v[6] - v[3]
    r = v[7]
    lo, hi = np.array(v[8:11]), np.array(v[11:14])
    grip, hertz, bar, height, ratio = KIND[kind]
    height = GRAVITY.get(name, height)
    mass = kerb + 75
    electric = turbo == 2
    kw = ps * 0.7355
    real_r, width, rim = tyre_radius(tyre)
    rim *= r / real_r
    load = [mass * 9.81 * s / 2 for s in (front, 1 - front)]
    un = [mass * 0.0235 + 4, mass * 0.0235 + 3]
    spring = [(q / 9.81 - u) * (2 * np.pi * hertz * f) ** 2 for q, u, f in zip(load, un, (1.0, 1.10))]
    damp = [2 * np.sqrt(k * (q / 9.81 - u)) for k, q, u in zip(spring, load, un)]
    size = mass / 1800 * (base / 2.857) ** 2
    sport = kind == SPORT
    travel = (0.085, 0.095) if kind < OFFROAD else (0.12, 0.13)
    brake = [mass * 9.81 * 1.12 * r * s / 2 for s in (0.70, 0.36)]
    grip_x = grip * tuned.get('grip', 1)
    lines = ['# %s, %d. Made by tools/build_carspecs.py: change the table there' % (title, year), '[car]', 'name = ' + title, 'kerb_mass = %d' % kerb, 'driver = 75', 'front_share = %.3f' % front,
             'gravity_height = %.3f' % (hi[1] * height), 'inertia = %.0f %.0f %.0f' % (2780 * size, 3120 * size, 600 * mass / 1800 * (hi[1] / 1.39) ** 2), 'wheelbase = %.4f' % base, 'track = %.4f %.4f' % (v[1] * 2, v[4] * 2),
             'tank = %g' % tank, '[body]', 'drag_area = %.3f' % (cda * tuned.get('drag', 1)), 'lift_area = 0.06 0.08', 'top_speed = 460', 'size = %.3f %.3f %.3f %.3f' % (min(hi[0] * 2, v[1] * 2 + width + 0.12), hi[1], lo[2], hi[2]),
             '[wheels]', 'unsprung = %.1f %.1f' % tuple(un), 'inertia = %.3f %.3f' % ((un[0] * 0.030 * (r / 0.33) ** 2,) * 2), 'radius = %.4f %.4f' % (r, r), 'width = %.3f %.3f' % (width, width), 'rim = %.4f %.4f' % (rim, rim),
             '[tyres]', 'spring = %.0f %.0f' % tuple(200000 * (q / 3500) ** 0.55 for q in load), 'damping = 400 400', 'load = %.0f %.0f' % tuple(q * 1.05 for q in load), 'grip_x = %.3f %.3f' % (grip_x, grip_x * 1.02), 'grip_y = %.3f %.3f' % (grip * 0.985, grip * 1.02),
             'load_sensitivity = 0.11', 'stiffness_x = %d' % (25 if sport else 22), 'stiffness_y = %s' % ('19 21.5' if sport else '16 19.5'), 'shape_x = 1.46', 'shape_y = 1.34', 'curve_x = -0.10', 'curve_y = -0.45', 'relaxation = 0.24 0.50', 'camber_grip = 0.85',
             'trail = 0.032', 'rolling = %.4f' % (0.0105 if not kind == OFFROAD else 0.0145),
             '[suspension]', 'spring = %.0f %.0f' % tuple(spring), 'bar = %.0f %.0f' % (spring[0] * bar, spring[1] * bar * (0.75 if drive == 0 else 1.15)), 'bump = %.0f %.0f' % tuple(d * 0.333 for d in damp), 'rebound = %.0f %.0f' % tuple(d * 0.589 for d in damp),
             'knee = 0.20', 'open = 0.62', 'travel_in = %.3f %.3f' % (travel[0], travel[0]), 'travel_out = %.3f %.3f' % (travel[1], travel[1]), 'bump_stop = %.3f' % (travel[0] * 0.55), 'roll_centre = %s' % ('0.05 0.10' if kind < OFFROAD else '0.18 0.24'),
             'anti_dive = 0.07', 'anti_lift = 0.22', 'anti_squat = 0.10', 'camber = %s' % ('-0.9 -1.4' if sport else '-0.5 -1.2'), 'camber_gain = -12 -16', 'toe = 0.03 0.10',
             '[steering]', 'ratio = %.1f' % ratio, 'lock = %d' % (ratio * 36), 'ackermann = 0.60', 'trail = 0.026',
             '[brakes]', 'torque = %.0f %.0f' % tuple(brake), 'hand_brake = %.0f' % (load[1] * 0.32), 'disc_mass = %.1f %.1f' % (mass * 0.0052, mass * 0.0036), 'disc_radius = %.3f %.3f' % (r * 0.42, r * 0.38), '[engine]']
    peak = kw * 1000
    if electric:
        lines += ['electric = 1', 'idle = 0', 'inertia = 0.045', 'displacement = 0', 'limit = %d' % limit, 'torque = %d' % torque, 'power = %.1f' % kw, 'recovery = %d' % (torque * 0.24)]
    else:
        drag = (20 * (cm3 / 2993) ** 0.8, 0.0085 * (cm3 / 2993) ** 0.9)
        rpm = [600, 1000, 1500, 2000, 3000, 4000, 5000, ps_rpm, limit]
        rpm = rpm if limit > 3000 else [500, 700, 900, 1100, 1300, 1500, 1700, ps_rpm, limit]  # a lorry
        rpm = sorted(set([q for q in rpm if q < ps_rpm - 250 or q >= ps_rpm]))
        at_peak = min(peak / (ps_rpm * np.pi / 30), torque)

        def curve(n):
            if n < low:
                return torque * (0.62 + 0.38 * np.sin(np.pi / 2 * max(n - 500, 0) / max(low - 500, 1)) ** 0.8)
            if n <= high:
                return torque
            if n <= ps_rpm:
                q = (n - high) / max(ps_rpm - high, 1)
                return torque + (at_peak - torque) * q ** 1.25
            return at_peak * (1 - 0.30 * ((n - ps_rpm) / max(limit - ps_rpm, 1)) ** 1.3)
        lines += ['displacement = %.3f' % (cm3 / 1000), 'idle = %d' % (560 if limit < 3000 else 750 if cylinders < 6 else 680), 'limit = %d' % limit, 'inertia = %.3f' % (0.055 + 0.045 * cm3 / 1000), 'torque = %d' % torque, 'power = %.1f' % kw, 'drag = %.1f %.4f' % drag]
        if turbo:
            air = 90 * cm3 / 1000
            fill = [0.80, 0.87, 0.92, 0.95, 0.98, 1.0, 0.99, 0.95, 0.86][:len(rpm)]
            need = max((curve(n) + drag[0] + drag[1] * n) / air / f for n, f in zip(rpm, fill) if n >= low)
            lines += ['air = %.1f' % air, 'boost = %.2f' % (need / 0.985 - 1 + 0.04), 'turbo_energy = %.0f' % (3500 * cm3 / 2993 * 0.7), 'turbine = %.5f' % (0.0385 * cm3 / 2993 * (max(low, 1500) / 2750) ** 0.9)]
        else:
            gross = [(curve(n) + drag[0] + drag[1] * n) / 0.985 for n in rpm]
            air = max(gross)
            fill = [q / air for q in gross]
            lines += ['air = %.1f' % air, 'boost = 0', 'turbo_energy = 3000', 'turbine = 0.03']
        if POPS.get(name):
            lines += ['pops = %d' % POPS[name]]
        lines += ['filling_rpm = ' + ' '.join('%d' % n for n in rpm), 'filling = ' + ' '.join('%.3f' % f for f in fill)]
    real_final = final * r / real_r
    stall = 200 if limit < 3000 else 215 if cm3 and cm3 < 1700 and not turbo else 235
    lines += ['[gearbox]', 'gears = ' + ' '.join('%.3f' % g for g in gears), 'reverse = %.3f' % (gears[0] * (0.95 if not electric else 1)), 'final = %.3f' % real_final, 'efficiency = %.4f' % tuned.get('efficiency', 0.90), 'fixed = %d' % electric, 'launch = %d' % (name in LAUNCH),
              'shift_time = %.2f' % (0.22 if sport or len(gears) > 6 else 0.34), 'converter = %.5f' % (torque / stall ** 2), 'converter_gain = 1.85', 'inertia = 0.04', '[differential]', 'front = %.2f' % drive, *(['front_most = %.2f' % MOST[name]] if name in MOST else []), 'lock_max = %d' % (300 if kind < OFFROAD else 900), 'preload = 30',
              '[model]', 'traffic = ' + model, 'cylinders = %d' % cylinders]
    os.makedirs(os.path.join(OUT, name), exist_ok=True)
    open(os.path.join(OUT, name, 'car.ini'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')


def main():
    geometry = models()
    tuning = os.path.join(ROOT, 'tools', 'carspecs_tuned.json')
    tuned = json.load(open(tuning)) if os.path.exists(tuning) else {}
    if len(sys.argv) > 1:
        for row in json.load(open(sys.argv[1])):
            if row['parts']:
                continue
            if row['car'] == M4[0]:
                tuned.setdefault(M4[0], {})['t100'] = round(row['t100'], 1)
            if row['car'] not in CARS:
                continue
            t = tuned.setdefault(row['car'], {})
            t['t100'] = round(row['t100'], 1)  # as measured
            miss = row['top'] / TOP[row['car']]
            if not 0.990 < miss < 1.004:
                t['drag'] = round(t.get('drag', 1) * float(np.clip(miss ** 3.2, 0.6, 1.4)), 4)
        json.dump(tuned, open(tuning, 'w'), indent=1)
    for name in CARS:
        build(name, geometry, tuned.get(name, {}))
    rows = ['# Price list of the dealership. Made by tools/build_carspecs.py']
    every = []
    for name, c in CARS.items():
        drive = 'AWD' if name in MOST else {0: 'RWD', 1: 'FWD'}.get(c[8], 'AWD')
        every.append((c[3], name, c[1], c[2], c[4], round(c[12] * faster(name)), round(c[9] * faster(name)), c[6], tuned.get(name, {}).get('t100', c[22]), TOP[name], c[24], drive, WORDS[name], c[16]))
    m = M4
    every.append((m[3], m[0], m[1], m[2], m[4], m[5], m[6], m[7], tuned.get(m[0], {}).get('t100', m[8]), TOP[m[0]], m[10], m[11], m[12], 6))
    every.sort()
    rows += ['[cars]', 'list = ' + ' '.join(e[1] for e in every)]
    for price, name, title, year, category, ps, nm, kg, t100, top, tank, drive, words, cylinders in every:
        rows += ['[%s]' % name, 'title = ' + title, 'year = %d' % year, 'price = %d' % price, 'category = ' + category[0], 'category_en = ' + category[1], 'power = %d' % ps, 'torque = %d' % nm, 'mass = %d' % kg, 't100 = %g' % t100, 'top = %d' % top,
                 'tank = %g' % tank, 'drive = ' + drive, 'text = ' + words[0], 'text_en = ' + words[1], 'cylinders = %d' % cylinders]
    open(os.path.join(OUT, 'cars.ini'), 'w', encoding='utf-8').write('\n'.join(rows) + '\n')
    print(len(every), 'cars')


if __name__ == '__main__':
    main()
