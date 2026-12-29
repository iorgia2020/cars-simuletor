"""The voices of all people: game/data/voices/greek.bin and english.bin. Nobody was recorded: they are made by Supertonic 3 (Supertone Inc., OpenRAIL-M),
mixed from its ten voices. Every line is listened to by Whisper; a line that it does not understand is spoken again.
People of the streets speak with feeling: the same made-up voices, spoken by Chatterbox (tools/chatterbox.py).
usage: build_voices.py <voices.txt, written by GreeceCarSimulator.exe --test --part economy> <el|en> [folder for the parts that are ready] [folder of Chatterbox] [part/parts: prepares these lines only]"""
import difflib
import hashlib
import os
import re
import struct
import subprocess
import sys
import unicodedata

import numpy as np
import scipy.signal as ss

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
OUT = os.path.join(ROOT, 'game', 'data', 'voices')
RATE = 48000
# voice: shares of the ten voices, speed
VOICES = {
    'narrator': ({'M2': 1}, 0.95), 'you': ({'M1': 1}, 1.05), 'stelios': ({'M5': 1}, 0.97), 'dina': ({'F4': 1}, 1.08), 'aris': ({'M3': 1}, 1.0),
    'vlachou': ({'F1': 1}, 1.05), 'nikitas': ({'M4': 0.6, 'M1': 0.4}, 1.0), 'tasos': ({'M4': 1}, 1.12), 'leonidas': ({'M2': 0.55, 'M3': 0.45}, 0.96), 'rea': ({'F5': 1}, 1.0),
    'woman': ({'F2': 1}, 1.08), 'mechanic': ({'M4': 0.5, 'M5': 0.5}, 1.08), 'saleswoman': ({'F3': 1}, 1.05), 'dealer': ({'M3': 0.5, 'M1': 0.5}, 1.06),
    'passenger': ({'F1': 0.5, 'F4': 0.5}, 1.10), 'passenger2': ({'M4': 0.5, 'M2': 0.5}, 1.08), 'police': ({'M3': 0.7, 'M4': 0.3}, 1.08),
    'driver1': ({'M4': 0.7, 'M3': 0.3}, 1.14), 'driver2': ({'M5': 0.7, 'M1': 0.3}, 1.12), 'driver3': ({'F1': 0.6, 'F2': 0.4}, 1.14),
    'walker1': ({'M1': 0.7, 'M4': 0.3}, 1.10), 'walker2': ({'M2': 0.6, 'M5': 0.4}, 1.08), 'walker3': ({'F4': 0.6, 'F3': 0.4}, 1.10), 'walker4': ({'F5': 0.6, 'F2': 0.4}, 1.06),
    'manolios': ({'M5': 0.6, 'M2': 0.4}, 1.05), 'vasiliki': ({'F3': 0.5, 'F1': 0.5}, 0.98), 'stratis': ({'M1': 0.4, 'M5': 0.6}, 1.08),
    'rival': ({'M1': 0.5, 'M3': 0.5}, 1.05), 'rival2': ({'F2': 0.5, 'F5': 0.5}, 1.05)}
SAID = {'el': [('M3', 'Μ τρία'), ('20.000 €', 'είκοσι χιλιάδες ευρώ'), ('Παραλήπτης: Σ.', 'Παραλήπτης: Σίγμα.'), ('Audi', 'Άουντι'), ('Mercedes', 'Μερσεντές'), ('Patrol', 'Πάτρολ')],
        'en': [('M3', 'M three'), ('20,000 €', 'twenty thousand euros')]}


FEELING = {'police': 0.9, 'driver1': 1.0, 'driver2': 1.0, 'driver3': 1.0, 'narrator': None}  # others follow the text


def feeling(who, text):
    calm = FEELING.get(who, 0.7)
    return calm + (0.15 if text.count('!') else -0.1)


def key(voice, text):
    h = 14695981039346656037
    for s in (voice, text):
        for c in s.encode() + b'\xff':
            h = (h ^ c) * 1099511628211 & 0xFFFFFFFFFFFFFFFF
    return h


def spoken(text, language):
    for a, b in SAID[language]:
        text = text.replace(a, b)
    text = re.sub('[«»“”]', '', text).replace('…', '... ')
    return re.sub(r'^[ .]+', '', re.sub(' +', ' ', text)).strip()


def plain(text):
    t = ''.join(c for c in unicodedata.normalize('NFD', text.lower()) if not unicodedata.combining(c))
    for a, b in (('ς', 'σ'), ('ει', 'ι'), ('οι', 'ι'), ('υι', 'ι'), ('η', 'ι'), ('υ', 'ι'), ('ω', 'ο'), ('αι', 'ε')):  # the same sound
        t = t.replace(a, b)
    return re.sub(r'[^\wα-ω]', '', t)


def finish(x, rate, voice):
    x = ss.resample_poly(x.astype(float), RATE // 300, rate // 300)
    x = ss.sosfilt(ss.butter(2, 70, 'high', fs=RATE, output='sos'), x)
    n = RATE // 100
    level = np.sqrt((x[:len(x) // n * n].reshape(-1, n) ** 2).mean(1))
    top = np.percentile(level, 95)
    heard = np.nonzero(level > top * 0.03)[0]
    x = x[max(heard[0] * n - RATE // 25, 0):min(heard[-1] * n + RATE // 8, len(x))]
    if voice == 'police':  # over a loudspeaker on the roof
        x = ss.sosfilt(ss.butter(3, (420, 3300), 'band', fs=RATE, output='sos'), x)
        x = np.tanh(x / np.sqrt((x ** 2).mean()) * 0.9)
    # quiet words a little louder, loud ones a little softer
    e = np.sqrt(ss.lfilter([1 - np.exp(-1 / (0.02 * RATE))], [1, -np.exp(-1 / (0.02 * RATE))], x ** 2)) + 1e-6
    middle = np.sqrt(np.mean(e[e > e.max() * 0.15] ** 2))
    x = x * np.clip((middle / np.maximum(e, middle * 0.25)) ** 0.35, 0.6, 1.5)
    x *= 0.13 / np.sqrt(np.mean(x[e > e.max() * 0.15] ** 2))
    x = np.where(np.abs(x) > 0.6, np.sign(x) * (0.6 + 0.35 * np.tanh((np.abs(x) - 0.6) / 0.35)), x)
    k = RATE // 100
    x[:k] *= np.linspace(0, 1, k)
    x[-3 * k:] *= np.linspace(1, 0, 3 * k)
    return x


def packets(x):  # with ffmpeg; the packets are taken out of the Ogg pages
    raw = (np.clip(x, -1, 1) * 32767).astype('<i2').tobytes()
    b = subprocess.run(['ffmpeg', '-v', 'error', '-f', 's16le', '-ar', str(RATE), '-ac', '1', '-i', '-', '-c:a', 'libopus', '-b:a', '20k', '-vbr', 'on', '-application', 'voip',
                        '-frame_duration', '40', '-f', 'ogg', '-'], input=raw, stdout=subprocess.PIPE, check=True).stdout
    out, part, at = [], b'', 0
    while at < len(b):
        assert b[at:at + 4] == b'OggS'
        n = b[at + 26]
        sizes, at = b[at + 27:at + 27 + n], at + 27 + n
        for s in sizes:
            part += b[at:at + s]
            at += s
            if s < 255:
                out.append(part)
                part = b''
    assert out[0][:8] == b'OpusHead' and struct.unpack('<H', out[0][10:12])[0] == 312
    return b''.join(struct.pack('<H', len(p)) + p for p in out[2:])


def main():
    language = sys.argv[2]
    keep = sys.argv[3] if len(sys.argv) > 3 else None
    lines = [q.split('\t') for q in open(sys.argv[1], encoding='utf-8').read().split('\n') if q]
    lines = [(w, t) for w, l, t in lines if l == language]
    from faster_whisper import WhisperModel
    from supertonic import TTS
    from supertonic.core import Style
    tts = TTS(model_dir=None, auto_download=True, intra_op_num_threads=2)
    ear = WhisperModel('small', device='cpu', compute_type='int8', cpu_threads=2, download_root=keep and os.path.join(keep, 'w'))
    base = {}
    actor = None
    street = {w for w in VOICES if re.match('driver|walker|passenger|rival|police|woman|mechanic|dealer|saleswoman', w)}
    share = [int(q) for q in sys.argv[5].split('/')] if len(sys.argv) > 5 else None
    REFERENCE = {'el': 'Λοιπόν, άκου να δεις τι έγινε χθες το βράδυ. Γύριζα σπίτι με το αμάξι, και ξαφνικά βλέπω μπροστά μου έναν φίλο από το σχολείο!', 'en': 'So, listen to what happened last night. I was driving home, and suddenly I see a friend from school right in front of me!'}
    ready, bad = [], []
    for number, (who, text) in enumerate(lines):
        lively = who in street and language == 'el' and len(sys.argv) > 4
        if share and (not lively or number % share[1] != share[0]):
            continue
        mix, speed = VOICES[who]
        say = spoken(text, language)
        mark = hashlib.sha1(repr((sorted(mix.items()), speed, say, language, who == 'police', 5) + ((feeling(who, text), 'lively') if lively else ())).encode()).hexdigest()[:16]
        path = keep and os.path.join(keep, 'p_' + mark + '.npz')
        if path and os.path.exists(path):
            q = np.load(path)
            data, n, best, heard = q['data'].tobytes(), int(q['n']), float(q['best']), str(q['heard'])
        else:
            for v in mix:
                if v not in base:
                    base[v] = tts.get_voice_style(voice_name=v)
            style = Style(sum(base[v].ttl * w for v, w in mix.items()).astype(np.float32), sum(base[v].dp * w for v, w in mix.items()).astype(np.float32))
            best, x, heard, rate = -1, None, '', tts.sample_rate
            hear = lambda w, r: ' '.join(t.text.strip() for t in ear.transcribe(ss.resample_poly(w, 16000 // 100, r // 100).astype(np.float32), language=language, beam_size=1, condition_on_previous_text=False)[0])
            if lively:
                if actor is None:
                    from chatterbox import Chatterbox
                    actor = Chatterbox(sys.argv[4])
                if who not in actor.voices:
                    np.random.seed(7)
                    w, _ = tts.synthesize(REFERENCE[language], voice_style=style, lang=language, total_steps=16, speed=speed)
                    actor.voice(who, np.asarray(w[0], float), tts.sample_rate)
                for attempt in range(6):
                    w = actor.say(say, language, who, feeling(who, text) - 0.06 * attempt, 0.8 - 0.04 * attempt, int(mark[:7], 16) + attempt)
                    if w is None or not 0.035 < len(w) / 24000 / len(say) < 0.13:
                        continue
                    got = hear(w, 24000)
                    match = difflib.SequenceMatcher(None, plain(say), plain(got), autojunk=False).ratio()
                    if match > best:
                        best, x, heard, rate = match, w, got, 24000
                    if best > 0.93:
                        break
                if best < 0.84:
                    best = -1  # nobody would understand it: the calm voice
            for attempt in range(5 if best < 0 else 0):
                np.random.seed(int(mark[:7], 16) + attempt)
                w, _ = tts.synthesize(say, voice_style=style, lang=language, total_steps=12, speed=speed * (1 - 0.03 * attempt))
                w = np.asarray(w[0], float)
                s, _ = ear.transcribe(ss.resample_poly(w, 160, 441).astype(np.float32), language=language, beam_size=1, condition_on_previous_text=False)
                got = ' '.join(t.text.strip() for t in s)
                match = difflib.SequenceMatcher(None, plain(say), plain(got), autojunk=False).ratio()
                if match > best:
                    best, x, heard, rate = match, w, got, tts.sample_rate
                if best > 0.9:
                    break
            x = finish(x, rate, who)
            data, n = packets(x), len(x)
            if path:
                np.savez(path, data=np.frombuffer(data, np.uint8), n=n, best=best, heard=heard)
        if best < 0.86:
            bad.append((round(best, 2), who, say, heard))
        ready.append((key(who, text), data, n))
        if number % 20 == 0:
            print(number, 'of', len(lines), flush=True)
    if share:
        return
    os.makedirs(OUT, exist_ok=True)
    at = 12 + 20 * len(ready)
    table, body = b'', b''
    for k, data, n in ready:
        table += struct.pack('<QIII', k, at + len(body), len(data), n)
        body += data
    open(os.path.join(OUT, {'el': 'greek', 'en': 'english'}[language] + '.bin'), 'wb').write(struct.pack('<4sII', b'GCVO', 1, len(ready)) + table + body)
    print(language, len(ready), 'lines, %.1f minutes, %.2f MB' % (sum(n for *_, n in ready) / RATE / 60, (len(table) + len(body)) / 1e6))
    for q in sorted(bad):
        print('  not well understood:', *q)


if __name__ == '__main__':
    main()
