"""Speaks with feeling: Chatterbox Multilingual (Resemble AI, MIT) as ONNX files of onnx-community/chatterbox-multilingual-ONNX in the folder given.
The colour of a voice comes from a few seconds of a made-up voice (see build_voices.py): nobody real is imitated."""
import os
import unicodedata

import numpy as np
import onnxruntime as ort
import scipy.signal as ss
from tokenizers import Tokenizer

START, STOP, RATE = 6561, 6562, 24000


class Chatterbox:
    def __init__(self, folder, threads=2):
        o = ort.SessionOptions()
        o.intra_op_num_threads = threads
        load = lambda n: ort.InferenceSession(os.path.join(folder, 'onnx', n + '.onnx'), o, providers=['CPUExecutionProvider'])
        self.encoder, self.embed, self.model, self.decoder = load('speech_encoder'), load('embed_tokens'), load('language_model_q4'), load('conditional_decoder')
        self.words = Tokenizer.from_file(os.path.join(folder, 'tokenizer.json'))
        self.voices = {}

    def voice(self, name, x, rate):
        x = ss.resample_poly(x, RATE // 300, rate // 300)[:RATE * 10]
        self.voices[name] = self.encoder.run(None, {'audio_values': x[None].astype(np.float32)})

    def embedded(self, ids, places, feeling):
        return self.embed.run(None, {'input_ids': ids, 'position_ids': places.astype(np.int64), 'exaggeration': np.array([feeling], np.float32)})[0]

    def say(self, text, language, voice, feeling=0.6, heat=0.8, seed=0):
        """feeling: 0.5 calm .. 1.2 upset. Returns samples at 24000 per second, None when it finds no end"""
        colour, prompt, person, sound = self.voices[voice]
        dice = np.random.default_rng(seed)
        ids = np.array([self.words.encode('[%s]%s' % (language, unicodedata.normalize('NFKD', text.lower()))).ids], np.int64)
        e = np.concatenate((colour, self.embedded(ids, np.where(ids >= START, 0, np.arange(ids.shape[1])[None] - 1), feeling)), 1)
        past = {i.name: np.zeros([1, 16, 0, 64], np.float32) for i in self.model.get_inputs() if 'past' in i.name}
        mask, out, most = np.ones((1, e.shape[1]), np.int64), [START], 60 + len(text) * 4
        for i in range(most):
            logits, *now = self.model.run(None, dict(inputs_embeds=e, attention_mask=mask, **past))
            p = logits[0, -1].astype(float)
            used = np.unique(out)
            p[used] = np.where(p[used] < 0, p[used] * 1.3, p[used] / 1.3)
            p = np.exp((p - p.max()) / heat)
            p[p < 0.05] = 0
            p[START:STOP], p[STOP + 1:] = 0, 0  # only sounds and the end
            token = int(dice.choice(len(p), p=p / p.sum()))
            if token == STOP:
                break
            out.append(token)
            mask, past = np.ones((1, mask.shape[1] + 1), np.int64), dict(zip(past, now))
            e = self.embedded(np.array([[token]]), np.array([[i + 1]]), feeling)
        else:
            return None
        tokens = np.concatenate([prompt, np.array([out[1:]], np.int64)], 1)
        tokens = np.where(tokens >= START, 0, tokens)  # a word that is not a sound: silence
        return self.decoder.run(None, {'speech_tokens': tokens, 'speaker_embeddings': person, 'speaker_features': sound})[0][0].astype(float)
