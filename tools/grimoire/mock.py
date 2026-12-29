#!/usr/bin/env python3
"""mock.py -- un faux Mistral et un faux Claude pour le banc d'essai de Grimoire : memes chemins, memes flux, et des verifications
strictes de ce que le moteur envoie. Rien ne sort de la machine.

    python3 tools/grimoire/mock.py PORT [--fail N] [--slow s] [--text]     (--fail N : une requete du MJ sur N echoue en 503 ;
                                                 --text : Mistral ecrit ses appels en JSON dans son texte, comme un petit modele)

config.ini : mistral_url = claude_url = http://127.0.0.1:PORT, et des cles bidon. Le MJ suit un petit script : il lit l'etat, tente
un outil impossible, agit d'apres le dernier mot du joueur (« sud », « odile »…), raconte et rend la parole. GET /report : le bilan.
"""
import base64, json, math, struct, sys, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

FAIL = int(sys.argv[sys.argv.index('--fail') + 1]) if '--fail' in sys.argv else 0
SLOW = float(sys.argv[sys.argv.index('--slow') + 1]) if '--slow' in sys.argv else 0
BAD, N, HIST = [], dict(mistral=0, claude=0, tts=0, stt=0, maxbody=0, restarts=0), {}
def need(c, what):
    if not c: BAD.append(what); print('MOCK FAUX', what, file=sys.stderr, flush=True)

def plan(last, step):
    """ce que fait le MJ a l'etape step d'un tour : (texte, [(outil, arguments)])"""
    w = last.lower().split('[maintenant]')[-1].split('[si cette parole')[0]
    if 'commence' in w or 'reprend' in w:
        return ("Le soir tombe. Des corbeaux passent, par centaines. Que faites-vous ?", [('attendre_joueur', {'joueur': 1})]) if step else ("", [('lire_etat', {})])
    if step == 0:
        act = ('deplacer', {'vers': 'est'}) if 'est' in w.split('a dit')[-1].split() else ('interagir', {'joueur': 1, 'cible': 'odile', 'action': 'parler'}) if 'odile' in w.split('a dit')[-1] else ('tester', {'joueur': 1, 'competence': 'perception', 'difficulte': 'moyen', 'raison': 'Observer les alentours'})
        return ("Voyons cela.", [act, ('attaquer', {'joueur': 1, 'cible': 'licorne'})])
    if step == 1: return ("", [('parler', {'personnage': 'odile', 'texte': "Refermez la crypte, je vous en prie.", 'emotion': 'sad'}), ('noter', {'type': 'joueur', 'joueur': 1, 'texte': "Prend l'initiative."})])
    return ("Le vent se leve, et les corbeaux se taisent. A vous.", [('attendre_joueur', {'joueur': 2})])

class H(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def head(self, code, kind, extra=()):
        self.send_response(code); self.send_header('Content-Type', kind)
        for k, v in extra: self.send_header(k, v)
        self.end_headers()
    def sse(self, evs):
        self.head(200, 'text/event-stream', [('Transfer-Encoding', 'chunked')])
        def put(b): self.wfile.write(b'%x\r\n%s\r\n' % (len(b), b)); self.wfile.flush()
        for name, d in evs:
            b = (('event: %s\n' % name if name else '') + 'data: ' + (d if isinstance(d, str) else json.dumps(d, ensure_ascii=len(str(d)) % 2 == 0)) + '\n\n').encode()
            c = len(b) // 2; put(b[:c]); put(b[c:])     # (coupe n'importe ou, meme dans un caractere)
        self.wfile.write(b'0\r\n\r\n'); self.wfile.flush()
    def plain(self, code, obj): b = json.dumps(obj).encode(); self.head(code, 'application/json', [('Content-Length', str(len(b)))]); self.wfile.write(b)
    def do_GET(self): self.plain(200, dict(N, bad=BAD))
    def do_POST(self):
        body = self.rfile.read(int(self.headers['Content-Length']))
        N['maxbody'] = max(N['maxbody'], len(body))
        try: getattr(self, {'/v1/chat/completions': 'mistral', '/v1/messages': 'claude', '/v1/audio/speech': 'tts', '/v1/audio/transcriptions': 'stt'}[self.path])(body)
        except BrokenPipeError: pass
        except Exception as e: need(False, 'mock : %r' % e); raise
    def down(self, k):
        N[k] += 1; time.sleep(SLOW)
        if FAIL and N[k] % FAIL == 0: self.plain(503, {'message': 'service indisponible', 'error': {'message': 'overloaded'}}); return True
    def grow(self, k, msgs):    # l'histoire ne fait que s'allonger, ou repart d'un condense
        old = HIST.get(k, []); HIST[k] = msgs
        if msgs[:len(old)] != old: N['restarts'] += 1; need(len(msgs) == 1, k + " : l'historique a ete modifie")

    def mistral(self, body):
        q = json.loads(body); m = q['messages']
        need(self.headers['Authorization'] == 'Bearer essai-mistral', 'cle mistral')
        need(m[0]['role'] == 'system' and len(m[0]['content']) > 500, 'consignes'); need(q['stream'] is True, 'stream')
        names = {t['function']['name'] for t in q['tools']}
        for t in q['tools']: need(t['type'] == 'function' and t['function']['parameters']['type'] == 'object' and set(t['function']['parameters'].get('required', [])) <= set(t['function']['parameters']['properties']), 'schema ' + t['function']['name'])
        wait = []
        for a, b in zip(m, m[1:] + [None]):
            if a['role'] == 'assistant':
                need(not wait, 'appel sans reponse'); wait = [c['id'] for c in a.get('tool_calls', [])]
                for c in a.get('tool_calls', []): need(c['function']['name'] in names, 'outil inconnu'); json.loads(c['function']['arguments'])
            elif a['role'] == 'tool': need(wait and a['tool_call_id'] == wait.pop(0), 'ordre des resultats')
            elif a['role'] == 'user': need(not wait, 'parole avant les resultats')
            if a['role'] == 'tool' and b: need(b['role'] in ('tool', 'assistant'), 'apres un resultat : ' + b['role'])
        need(m[-1]['role'] in ('user', 'tool'), 'dernier message')
        if self.down('mistral'): return
        self.grow('mistral', m[1:])
        i = max(i for i, x in enumerate(m) if x['role'] == 'user'); step = sum(x['role'] == 'assistant' for x in m[i:])
        text, calls = plan(m[i]['content'], step)
        if '--text' in sys.argv and step == 1: text, calls = 'Il se retourne. ' + json.dumps([dict(name=n, arguments=a) for n, a in calls], ensure_ascii=False), []
        ev = [(None, dict(object='chat.completion.chunk', choices=[dict(index=0, delta=dict(role='assistant', content=''), finish_reason=None)]))]
        for w in text.split(' ') if text else []: ev.append((None, dict(choices=[dict(index=0, delta=dict(content=w + ' '), finish_reason=None)])))
        tc = [dict(index=k, id='c%d_%d' % (N['mistral'], k), function=dict(name=n, arguments=json.dumps(a))) for k, (n, a) in enumerate(calls)]
        ev.append((None, dict(choices=[dict(index=0, delta=dict(content='', tool_calls=tc), finish_reason='tool_calls')], usage=dict(prompt_tokens=len(body) // 4, completion_tokens=60, total_tokens=0, prompt_tokens_details=dict(cached_tokens=len(body) // 8)))))
        self.sse(ev + [(None, '[DONE]')])

    def claude(self, body):
        q = json.loads(body); m = q['messages']
        need(self.headers['x-api-key'] == 'essai-claude' and self.headers['anthropic-version'], 'en-tetes claude')
        need('temperature' not in q and q['thinking'] == {'type': 'adaptive'} and q['max_tokens'] >= 4000, 'parametres claude')
        need(m[0]['role'] == 'user', 'premier message'); wait = []
        for a, b in zip(m, m[1:] + [None]):
            need(not b or a['role'] != b['role'], 'deux messages de suite du meme role')
            if a['role'] == 'user':
                got = [c['tool_use_id'] for c in a['content'] if c['type'] == 'tool_result']
                need(got == wait, 'resultats %s pour %s' % (got, wait)); need([c['type'] for c in a['content']] == sorted((c['type'] for c in a['content']), key=lambda t: t != 'tool_result'), 'resultats en tete')
            wait = [c['id'] for c in a['content'] if c['type'] == 'tool_use']
            for c in a['content']:
                if c['type'] == 'thinking': need(c['signature'].startswith('sig'), 'signature')
                if c['type'] == 'text': need(c['text'].strip(), 'texte vide')
        if self.down('claude'): return
        self.grow('claude', m)
        i = max(i for i, x in enumerate(m) if x['role'] == 'user' and any(c['type'] == 'text' for c in x['content'])); step = sum(x['role'] == 'assistant' for x in m[i:])
        text, calls = plan(m[i]['content'][-1]['text'], step); calls = [c for c in calls if c[0] != 'attendre_joueur']
        ev = [('message_start', dict(type='message_start', message=dict(id='m', usage=dict(input_tokens=100, cache_read_input_tokens=len(body) // 5, cache_creation_input_tokens=50, output_tokens=1))))]
        def block(k, start, deltas): ev.append(('content_block_start', dict(type='content_block_start', index=k, content_block=start))); [ev.append(('content_block_delta', dict(type='content_block_delta', index=k, delta=d))) for d in deltas]; ev.append(('content_block_stop', dict(type='content_block_stop', index=k)))
        block(0, dict(type='thinking', thinking='', signature=''), [dict(type='signature_delta', signature='sig%d' % N['claude'])]); k = 1; ev.append(('ping', dict(type='ping')))
        if text and not calls: block(k, dict(type='text', text=''), [dict(type='text_delta', text=w + ' ') for w in text.split(' ')]); k += 1
        for n, a in calls: s = json.dumps(a); c = len(s) // 2; block(k, dict(type='tool_use', id='t%d_%d' % (N['claude'], k), name=n, input={}), [dict(type='input_json_delta', partial_json=x) for x in ('', s[:c], s[c:])]); k += 1
        ev += [('message_delta', dict(type='message_delta', delta=dict(stop_reason='tool_use' if calls else 'end_turn'), usage=dict(output_tokens=80))), ('message_stop', dict(type='message_stop'))]
        self.sse(ev)

    def tts(self, body):
        q = json.loads(body); N['tts'] += 1
        need(q['input'].strip() and len(q['input']) < 400 and q['response_format'] == 'pcm' and q['stream'], 'demande de voix'); need(q['voice_id'].startswith('fr_'), 'voix ' + q['voice_id'])
        n = int(24000 * min(1.2, .3 + len(q['input']) * .012)); ev = []
        for a in range(0, n, 2401): ev.append(('speech.audio.delta', dict(type='speech.audio.delta', audio_data=base64.b64encode(b''.join(struct.pack('<f', .3 * math.sin(i * .06)) for i in range(a, min(n, a + 2401)))).decode())))
        self.sse(ev + [('speech.audio.done', dict(type='speech.audio.done', usage={}))])
    def stt(self, body):
        N['stt'] += 1; i = body.find(b'RIFF'); need(i > 0 and struct.unpack('<HHI', body[i + 20:i + 28]) == (1, 1, 16000), 'WAV mono 16 kHz')
        need(b'name="language"\r\n\r\nfr' in body and b'name="model"' in body, 'champs'); n = struct.unpack('<I', body[i + 40:i + 44])[0]; need(9000 < n <= 20.2 * 32000, 'duree %.1f s' % (n / 32000))
        self.plain(200, dict(text=' Je vais parler à Odile. ', language='fr'))

ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()
