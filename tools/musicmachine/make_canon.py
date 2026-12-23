#!/usr/bin/env python3
"""make_canon.py -- l'exemple de MusicMachine : le canon de Pachelbel abrege (domaine public), trois violons et une basse.
    python3 -I tools/musicmachine/make_canon.py src/apps/musicmachine/data/canon.mid"""
import struct
import sys

PPQ = 480
NOTE = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}


def key(s):
    return NOTE[s[0]] + (s[1] == '#') + 12 * (int(s[-1]) + 1)


def seq(s, d):
    return [(key(a.split(':')[0]), float(a.split(':')[1]) if ':' in a else d) for a in s.split()]


VARIATIONS = [
    seq('F#5 E5 D5 C#5 B4 A4 B4 C#5', 1), seq('D5 C#5 B4 A4 G4 F#4 G4 E4', 1),
    seq('D4 F#4 A4 G4 F#4 D4 F#4 E4 D4 B3 D4 A4 G4 B4 A4 G4', .5),
    seq('D5 C#5 D5 D4 C#4 A4 E4 F#4 D4 D5 C#5 B4 C#5 F#5 A5 B5 G5 F#5 E5 G5 F#5 E5 D5 C#5 B4 A4 G4 F#4 E4 G4 F#4 E4', .25),
    seq('D4 E4 F#4 G4 A4 E4 A4 G4 F#4 B4 A4 G4 A4 G4 F#4 E4 D4 B3 B4 C#5 D5 C#5 B4 A4 G4 F#4 E4 B4 A4 B4 A4 G4', .25),
    seq('A5:.5 F#5 G5 A5:.5 F#5 G5 A5 A4 B4 C#5 D5 E5 F#5 G5 F#5:.5 D5 E5 F#5:.5 F#4 G4 A4 B4 A4 G4 A4 F#4 G4 A4 G4:.5 '
        'B4 A4 G4:.5 F#4 E4 F#4 E4 D4 E4 F#4 G4 A4 B4 G4:.5 B4 A4 B4:.5 C#5 D5 A4 B4 C#5 D5 E5 F#5 G5 A5', .25),
    seq('F#5 E5 D5 C#5 B4 A4 B4 C#5', 1), seq('D5 C#5 B4 A4 G4 F#4 G4 E4', 1)]
END = 80


def vlq(n):
    out = [n & 127]
    while n > 127:
        n >>= 7
        out.append(n & 127 | 128)
    return bytes(reversed(out))


def track(name, ch, program, pan, notes, tempo=b''):
    ev = [(0, 0, b'\xff\x03' + vlq(len(name)) + name.encode()), (0, 0, tempo)] if tempo else [(0, 0, b'\xff\x03' + vlq(len(name)) + name.encode())]
    if notes:
        ev += [(0, 0, bytes([0xC0 | ch, program])), (0, 0, bytes([0xB0 | ch, 10, pan]))]
    for at, d, k, v in notes:
        a, b = round(at * PPQ), round((at + d) * PPQ)
        ev += [(a, 2, bytes([0x90 | ch, k, v])), (b - 6, 1, bytes([0x80 | ch, k, 0]))]
    ev.sort(key=lambda e: e[:2])
    out, t = b'', 0
    for at, _, data in ev:
        out += vlq(at - t) + data
        t = at
    out += b'\0\xff\x2f\0'
    return b'MTrk' + struct.pack('>I', len(out)) + out


def main():
    tracks = [track('Canon', 0, 0, 64, [], b'\xff\x51\x03' + struct.pack('>I', round(60e6 / 76))[1:])]
    for i, last in enumerate(('D5', 'F#4', 'A4')):
        t, notes = 8 * (i + 1), []
        for part in VARIATIONS:
            for k, d in part:
                if t < END:
                    notes.append((t, d, k, 96 if t % 1 == 0 else 80))
                t += d
        notes.append((END, 4, key(last), 90))
        tracks.append(track('Violon %d' % (i + 1), i, 40, (34, 94, 64)[i], notes))
    bass = [(c * 8 + j, 1, k, 88) for c in range(END // 8) for j, (k, _) in enumerate(seq('D3 A2 B2 F#2 G2 D2 G2 A2', 1))]
    tracks.append(track('Violoncelle', 3, 42, 64, bass + [(END, 4, key('D2'), 88)]))
    with open(sys.argv[1], 'wb') as f:
        f.write(b'MThd' + struct.pack('>IHHH', 6, 1, len(tracks), PPQ) + b''.join(tracks))


main()
