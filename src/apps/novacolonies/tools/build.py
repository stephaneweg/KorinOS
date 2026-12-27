#!/usr/bin/env python3
# build.py -- construit Nova Colonies (build/main) : les sources dont l'objet est plus ancien qu'elles ou qu'un de
# leurs en-têtes (fichiers .d) sont recompilées, quelques-unes à la fois, puis l'édition des liens. Remplace make -j
# et un script bash, qui épuisent tous deux les descripteurs de fichiers sous Korin.
#   python3 -I tools/build.py [test] [-j N]
import os, subprocess, sys

P = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
O = '/tmp/build-novacolonies'
CXX = '/devtools/gcc/bin/g++'
FLAGS = ('-std=gnu++20 -O2 -g0 -ffunction-sections -fdata-sections -MMD -MP -Wall -Wno-sign-compare -Wno-unused-function '
         '-Isrc -Ithird_party -I/devtools/gcc/include -I/devtools/gcc/include/kits -I/devtools/gcc/include/freetype2').split()
LIBS = '-L/devtools/gcc/lib -luikit -laudiokit -lfreetype -lbrotlidec -lpng16 -lz lib/libglkit.a -lstdc++ -lm'.split()


def sources(test):
    out = []
    roots = ['src/core', 'src/data'] if test else ['src']
    for r in roots:
        for d, _, files in os.walk(os.path.join(P, r)):
            out += [os.path.relpath(os.path.join(d, f), P) for f in files if f.endswith('.cpp')]
    if test:
        out.append('tests/test_core.cpp')
    return sorted(out)


def stale(src, obj):
    if not os.path.exists(obj):
        return True
    t = os.path.getmtime(obj)
    if os.path.getmtime(os.path.join(P, src)) > t:
        return True
    dep = obj[:-2] + '.d'
    if os.path.exists(dep):
        text = open(dep).read().replace('\\\n', ' ')
        for line in text.split('\n'):
            if ':' not in line:
                continue
            for h in line.split(':', 1)[1].split():
                hp = h if os.path.isabs(h) else os.path.join(P, h)
                if os.path.exists(hp) and os.path.getmtime(hp) > t:
                    return True
    return False


def main():
    os.chdir(P)
    test = 'test' in sys.argv
    jobs = 2	# plus de tâches épuise les 64 descripteurs de Korin
    if '-j' in sys.argv:
        jobs = int(sys.argv[sys.argv.index('-j') + 1])
    if not os.path.exists('lib/libglkit.a'):
        subprocess.check_call(['bash', 'tools/make_glkit.sh'])
    srcs = sources(test)
    todo = [s for s in srcs if stale(s, os.path.join(O, s[:-4] + '.o'))]
    running = []
    failed = False

    def reap(block):
        nonlocal failed
        for p in list(running):
            if block or p[0].poll() is not None:
                p[0].wait()
                err = open(p[2]).read()
                if p[0].returncode != 0:
                    failed = True
                    sys.stdout.write(err)
                else:
                    msgs = [l for l in err.split('\n') if 'error' in l or 'warning' in l]
                    if msgs:
                        sys.stdout.write('\n'.join(msgs[:5]) + '\n')
                running.remove(p)
                if not block:
                    return

    for s in todo:
        obj = os.path.join(O, s[:-4] + '.o')
        os.makedirs(os.path.dirname(obj), exist_ok=True)
        print('  ' + s, flush=True)
        errf = obj + '.err'
        with open(errf, 'w') as ef:
            p = subprocess.Popen([CXX] + FLAGS + ['-c', s, '-o', obj], stdout=ef, stderr=ef, close_fds=True)
        running.append((p, s, errf))
        while len(running) >= jobs:
            reap(False)
            if len(running) >= jobs:
                running[0][0].wait()
    while running:
        reap(True)
    if failed:
        print('build : échec')
        return 1
    os.makedirs('build', exist_ok=True)
    objs = [os.path.join(O, s[:-4] + '.o') for s in srcs]
    if test:
        if subprocess.call([CXX] + objs + ['-lm', '-o', 'build/test_core'], close_fds=True):
            return 1
        return subprocess.call(['./build/test_core'], close_fds=True)
    if subprocess.call([CXX, '-Wl,--gc-sections'] + objs + LIBS + ['-o', 'build/main'], close_fds=True):
        print("build : échec de l'édition des liens")
        return 1
    subprocess.call(['/devtools/gcc/bin/strip', 'build/main'], close_fds=True)
    print('build : build/main')
    return 0


sys.exit(main())
