"""The instruments of the cars: what stands where. One table for the shapes (tools/build_dials.py) and for the game (data/cars/dials.ini).
Places in pixels of the picture 1280 x 536. dial: kind, x, y, radius, half of the angle, most, step of the large marks, small marks in one step, a label every, size of the numbers, 1: on the floor of another dial.
arrows: left x, right x, y, and where the lamps for the beams stand"""
SPEED, RPM, FUEL, TEMP, OIL, VOLT, POWER, CLOCK = range(8)


def two(most, revs, every=40, size=26, r=196, x=(372, 908), left=RPM):
    """The usual pair with a display between."""
    a = (RPM, x[0], 268, r, 130, revs, 1, 5, 1, size + 10) if left == RPM else (POWER, x[0], 268, r, 130, 100, 20, 4, 20, size)
    return [(SPEED, x[1], 268, r, 130, most, 20, 2, every, size), a]


CARS = {
    'bmw_m3_e46_2003': dict(made=True, dials=[(SPEED, 430, 250, 198, 135, 360, 20, 2, 40, 26), (RPM, 850, 250, 198, 135, 9, 1, 5, 1, 38), (FUEL, 118, 285, 84, 60, 1, 0.5, 2, 0.5, 19), (OIL, 1162, 285, 84, 60, 150, 50, 2, 50, 19)],
                            text='F1EFE9', red='FF5A12', needle='FF2B12', lcd='FF5A12', odo=(430, 370, 130), trip=(430, 405, 92), gear=(850, 388, 62), arrows=(612, 668, 44), lamps=(640, 372), logo='M', logo_at=(850, 313), warm=1),
    'nissan_skyline_gtr_r34_1999': dict(made=True, dials=[(SPEED, 985, 285, 170, 130, 340, 20, 2, 40, 23), (RPM, 590, 262, 205, 130, 10, 1, 2, 1, 38), (FUEL, 214, 428, 76, 60, 1, 0.5, 2, 0.5, 18), (TEMP, 214, 262, 76, 60, 130, 40, 2, 40, 17)],
                                        text='F4F2EC', red='FF2A14', needle='FF4A16', lcd='FFB040', odo=(985, 385, 128), trip=(985, 418, 90), gear=(590, 392, 60), arrows=(760, 806, 60), lamps=(590, 330), logo='GT-R', logo_at=(985, 338)),
    'mitsubishi_lancer_evo_ix_2006': dict(made=True, dials=[(SPEED, 816, 262, 190, 130, 340, 20, 2, 40, 26), (RPM, 404, 262, 190, 130, 9, 1, 2, 1, 38), (FUEL, 1094, 178, 71, 60, 1, 0.5, 2, 0.5, 18), (TEMP, 1094, 360, 71, 60, 130, 65, 2, 65, 17)],
                                          text='F6F4F0', red='FF2414', needle='FF2A14', lcd='FF5A2A', odo=(816, 328, 118), trip=(816, 366, 92), gear=(404, 326, 56), arrows=(584, 636, 58), lamps=(404, 384)),
    'toyota_supra_a80_1997': dict(made=True, dials=[(SPEED, 838, 262, 180, 130, 340, 20, 2, 40, 25), (RPM, 440, 262, 180, 130, 9, 1, 2, 1, 36), (FUEL, 158, 300, 78, 60, 1, 0.5, 2, 0.5, 18), (TEMP, 1120, 300, 78, 60, 130, 65, 2, 65, 17)],
                                  text='F6F5F2', red='FF2414', needle='FF5A1E', lcd='FFB24A', odo=(838, 330, 112), trip=(838, 366, 88), gear=(440, 326, 54), arrows=(639, 330, 60), lamps=(440, 384)),
    'scania_r730_2014': dict(made=True, dials=[(SPEED, 850, 262, 180, 130, 200, 20, 2, 20, 26), (RPM, 430, 262, 180, 130, 3, 0.5, 2, 1, 34), (FUEL, 150, 300, 78, 60, 1, 0.5, 2, 0.5, 18), (TEMP, 1130, 300, 78, 60, 130, 65, 2, 65, 17)],
                             text='F4F6F8', red='FF2A18', needle='FF4A1E', lcd='CFE4FF', odo=(850, 330, 112), trip=(850, 366, 88), gear=(430, 326, 54), arrows=(600, 680, 70), lamps=(640, 384), logo='V8', logo_at=(430, 380)),
    'smart_fortwo_brabus_2004': dict(made=True, dials=[(SPEED, 640, 290, 214, 112, 270, 30, 2, 30, 30), (RPM, 170, 268, 126, 130, 7, 1, 2, 1, 26), (CLOCK, 1110, 268, 126, 180, 12, 3, 3, 3, 26)],
                                     text='EEF1F4', red='FF3A1E', needle='FF5A14', lcd='FFA04A', odo=(640, 378, 142), trip=(640, 412, 100), gear=(552, 412, 50), fuel_bar=(728, 420, 62), arrows=(560, 720, 252, 640, 252), lamps=(640, 322), slope='202226', floor='121316'),
    'citroen_c3_2005': dict(dials=[(SPEED, 640, 268, 232, 128, 260, 20, 2, 40, 27), (RPM, 258, 320, 120, 125, 7, 1, 2, 1, 24), (FUEL, 1022, 320, 120, 60, 1, 0.5, 4, 0.5, 22)],
                            text='E8ECF0', red='FF4020', needle='FF7A1A', lcd='FFB46A', odo=(640, 372, 150), trip=(640, 408, 100), gear=(258, 388, 50), arrows=(404, 876, 165, 893, 398), lamps=(893, 424), slope='23262B', floor='101216', ring='TRIM', depth=0.9),
    'nissan_micra_2014': dict(dials=two(280, 8, 40, 26), text='F2F4F6', red='FF3A1E', needle='FF5A1E', lcd='CFE6FF', odo=(640, 330, 118), trip=(640, 366, 96), gear=(640, 280, 60), fuel_bar=(640, 226, 104), arrows=(612, 668, 130), lamps=(640, 402), ring='CHROME', depth=0.9, bezel=0.8),
    'seat_leon_fr_2015': dict(dials=two(360, 8), text='F4F4F4', red='FF2A1A', needle='FF2A1A', lcd='F4F4F4', odo=(640, 330, 118), trip=(640, 366, 96), gear=(640, 280, 60), fuel_bar=(640, 226, 104), arrows=(612, 668, 130), lamps=(640, 402), logo='FR', logo_at=(372, 338), ring='ALU', depth=1.25),
    'audi_a2_2002': dict(dials=two(280, 7, 40, 24, 190, (366, 914)) + [(FUEL, 640, 142, 60, 60, 1, 0.5, 2, 0.5, 15), (TEMP, 640, 286, 60, 60, 130, 40, 2, 40, 15)], text='F0F0F0', red='FF3020', needle='FF2A1A', lcd='FF4A2A', odo=(914, 372, 128), trip=(914, 406, 90), gear=(366, 384, 56),
                         arrows=(540, 740, 66), lamps=(640, 372), ring='PLASTIC', depth=1.0),
    'bmw_218i_gran_tourer_2016': dict(dials=[(SPEED, 430, 256, 194, 132, 340, 20, 2, 40, 26), (RPM, 850, 256, 194, 132, 8, 1, 4, 1, 34), (FUEL, 126, 296, 84, 60, 1, 0.5, 2, 0.5, 18), (TEMP, 1154, 296, 84, 60, 150, 50, 2, 50, 18)],
                                      text='F6F0E6', red='FF4A12', needle='FF4A12', lcd='FF7A2A', odo=(430, 374, 130), trip=(430, 408, 92), gear=(850, 390, 62), arrows=(612, 668, 48), lamps=(640, 380), ring='GLOSS', depth=1.1),
    'mini_cooper_s_2015': dict(dials=[(SPEED, 720, 268, 230, 128, 380, 20, 2, 40, 30), (RPM, 318, 300, 150, 125, 8, 1, 4, 1, 28)], text='F4F0E8', red='FF3A20', needle='FF5A1A', lcd='FF8A3A', odo=(720, 372, 140), trip=(720, 408, 96), gear=(318, 384, 54), fuel_bar=(720, 336, 110),
                               arrows=(672, 768, 158, 462, 206), lamps=(462, 62), ring='CHROME', depth=1.2, bezel=1.5),
    'mini_cooper_s_2021': dict(dials=[(SPEED, 640, 268, 226, 128, 380, 20, 2, 40, 30), (RPM, 268, 300, 128, 125, 7, 1, 2, 1, 25), (FUEL, 1012, 300, 128, 60, 1, 0.5, 4, 0.5, 23)], text='F2F6FA', red='FF3A2A', needle='E8F2FF', lcd='8AD0FF', odo=(640, 372, 140), trip=(640, 408, 96), gear=(268, 372, 50),
                               arrows=(592, 688, 158, 890, 404), lamps=(890, 430), slope='15191F', floor='0A0D12', ring='GLOSS', depth=1.0, bezel=1.3),
    'kia_niro_hybrid_2020': dict(dials=two(280, 7, 40, 24, left=POWER), text='F0F6FF', red='3AC86A', needle='FF3A2A', lcd='DDEBFF', odo=(640, 330, 118), trip=(640, 366, 96), gear=(640, 280, 60), fuel_bar=(640, 226, 104), arrows=(612, 668, 130), lamps=(640, 402), ring='ALU', depth=1.1),
    'audi_tt_2008': dict(dials=two(380, 8, 40, 26, 190, (366, 914)) + [(TEMP, 640, 142, 60, 60, 130, 40, 2, 40, 15), (FUEL, 640, 286, 60, 60, 1, 0.5, 2, 0.5, 15)], text='FFFFFF', red='FF2A1A', needle='FF2010', lcd='FF4030', odo=(914, 372, 128), trip=(914, 406, 90), gear=(366, 384, 56),
                         arrows=(540, 740, 66), lamps=(640, 372), logo='TT', logo_at=(366, 334), ring='ALU', depth=1.7, bezel=2.0),
    'vw_new_beetle_2001': dict(dials=[(SPEED, 640, 268, 240, 118, 300, 20, 2, 40, 26), (RPM, 574, 372, 58, 110, 7, 1, 1, 7, 13, 1), (FUEL, 706, 372, 58, 60, 1, 0.5, 2, 1, 14, 1)], text='DCE8FF', red='FF3A3A', needle='FF3030', lcd='7AA8FF', odo=(640, 442, 120), trip=(640, 200, 90), gear=(640, 474, 44),
                               arrows=(592, 688, 150, 730, 276), lamps=(552, 262), slope='1B2130', floor='0B0E16', ring='CHROME', depth=1.2, bezel=1.4),
    'mercedes_c200_coupe_2017': dict(dials=two(380, 7, 40, 25), text='FFFFFF', red='FF3020', needle='FF3322', lcd='FFFFFF', odo=(640, 330, 118), trip=(640, 366, 96), gear=(640, 280, 60), fuel_bar=(640, 226, 104), arrows=(612, 668, 130), lamps=(640, 402), slope='34373C', floor='17191C', ring='CHROME', depth=1.8, bezel=2.0),
    'nissan_patrol_1995': dict(dials=[(SPEED, 850, 262, 188, 125, 260, 20, 2, 40, 28), (RPM, 430, 262, 188, 125, 6, 1, 2, 1, 32), (FUEL, 126, 280, 88, 50, 1, 0.5, 2, 0.5, 19), (TEMP, 1154, 280, 88, 50, 130, 40, 2, 40, 18)], text='EDEBDD', red='E0301C', needle='FF7A20', lcd='C8D8A0', odo=(850, 366, 136), trip=(850, 402, 96),
                               gear=(430, 384, 56), arrows=(612, 668, 48), lamps=(640, 372), slope='202020', floor='141414', ring='TRIM', depth=0.8),
    'jeep_wrangler_rubicon_2003': dict(dials=[(SPEED, 830, 268, 180, 128, 260, 20, 2, 40, 26), (RPM, 450, 268, 180, 128, 6, 1, 4, 1, 32), (OIL, 150, 158, 82, 55, 150, 50, 2, 50, 17), (VOLT, 150, 374, 82, 55, 18, 6, 2, 6, 17), (TEMP, 1130, 158, 82, 55, 130, 40, 2, 40, 17), (FUEL, 1130, 374, 82, 55, 1, 0.5, 2, 0.5, 18)],
                                       text='E8F0E0', red='FF3A20', needle='FF8A1A', lcd='9AE0A0', odo=(830, 370, 130), trip=(830, 404, 92), gear=(450, 384, 54), arrows=(616, 664, 60), lamps=(640, 392), slope='1D201D', floor='0E100E', ring='PLASTIC', depth=1.0),
    'audi_etron_55_2020': dict(flat=1, dials=[(SPEED, 960, 268, 196, 130, 340, 20, 2, 40, 28), (POWER, 320, 268, 196, 130, 100, 20, 4, 20, 28)], text='FFFFFF', red='34C9FF', needle='FF3A2A', lcd='FFFFFF', odo=(640, 420, 150), trip=(640, 456, 120), gear=(640, 330, 70), speed_text=(640, 196, 130), fuel_bar=(640, 380, 170),
                               arrows=(470, 810, 60), lamps=(640, 90), slope='0E1218', floor='05070A'),
    'tesla_model_3_2021': dict(flat=1, dials=[], text='FFFFFF', red='E82127', needle='FFFFFF', lcd='FFFFFF', odo=(165, 400, 200), trip=(165, 440, 180), gear=(60, 60, 90), speed_text=(165, 200, 220), fuel_bar=(165, 350, 220), arrows=(44, 286, 200, 270, 62), lamps=(165, 40), slope='101214', floor='101214'),
}


def write(path):
    out = ['# Instruments of the cars. Written by tools/build_dials.py from tools/dial_table.py', '[cars]', 'list = ' + ' '.join(CARS)]
    for name, c in CARS.items():
        out.append('[%s]' % name)
        for k, v in c.items():
            if k == 'dials':
                out.append('dials = %d' % len(v))
                out += ['dial%d = %s' % (i, ' '.join('%g' % x for x in d)) for i, d in enumerate(v)]
            elif k not in ('made', 'ring', 'depth', 'bezel'):
                out.append('%s = %s' % (k, ' '.join('%g' % x for x in v) if isinstance(v, tuple) else v))
    open(path, 'w', encoding='utf-8').write('\n'.join(out) + '\n')
