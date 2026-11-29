"""fuzz_n3ds : des programmes ARM11 au hasard pour le coeur 3DS (docs/EMULATEURS.md) : l'interprete contre le
recompilateur, un hote contre l'autre (AArch64 sous qemu-aarch64, x86-64). Chaque programme fait trois tours d'un corps
d'instructions tirees au hasard (traitement de donnees et decaleur, conditions, multiplications, memoire a cheval sur
deux pages, LDM / STM, LDREX / STREX, sauts, sous-programmes ARM et Thumb, VFP scalaire et vecteurs courts, et des
instructions que les recompilateurs laissent a l'interprete) ; apres chaque tour, les registres, CPSR, FPSCR et
d0-d15 sont ranges, puis tout est ecrit par svcOutputDebugString avec le tampon de donnees. Deux bancs (run_n3ds)
doivent ecrire la meme chose.

    python3 -I tools/emu/fuzz_n3ds.py [--seeds 1-200] [--out DOSSIER] [--keep] "CMD A" "CMD B" ...
      CMD : la commande d'un banc, {elf} y est remplace par le programme, par ex.
            "N3DS_NOJIT=1 ~/n3h/run_n3ds {elf} 20"   "~/n3h/run_n3ds {elf} 20"
    python3 -I tools/emu/fuzz_n3ds.py --gen SEED fichier.S    (le source seul)

Il faut arm-none-eabi-gcc. Les bits cumulatifs du FPSCR (IOC ... IDC) sont compares a part : A64 et SSE ne les levent
pas toujours pareil (docs/EMULATEURS.md, 3DS sur le PC).
"""
import os
import random
import subprocess
import sys

POOL = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 14]
CONDS = ["eq", "ne", "cs", "cc", "mi", "pl", "vs", "vc", "hi", "ls", "ge", "lt", "gt", "le"]
DP = ["and", "eor", "sub", "rsb", "add", "adc", "sbc", "rsc", "tst", "teq", "cmp", "cmn", "orr", "mov", "bic", "mvn"]
BUF_PAGES = 4
ITER = 3
FLOATS = [0x00000000, 0x80000000, 0x3F800000, 0xBF800000, 0x00000001, 0x80000001, 0x007FFFFF, 0x00800000, 0x80800000,
          0x7F7FFFFF, 0xFF7FFFFF, 0x7F800000, 0xFF800000, 0x7FC00000, 0xFFC00001, 0x7F800001, 0x7FA00000, 0x3F000000,
          0x3FC00000, 0x40200000, 0xBFC00000, 0x4F000000, 0x4F7FFFFF, 0xCF000000, 0xCF000001, 0x4F800000, 0x5F800000,
          0x34000000, 0x00400000, 0x3EAAAAAB, 0x40490FDB, 0x42C80000, 0x447A0000]
FPSCRS = [0x00000000, 0x03C00000, 0x01000000, 0x02000000, 0x00400000, 0x00800000, 0x00C00000, 0x03000000, 0x01C00000]


class Gen:
    def __init__(self, seed):
        self.r = random.Random(seed)
        self.out = []
        self.lab = 0
        self.thumbs = []
        self.subs = []

    def e(self, s):
        self.out.append("\t" + s)

    def label(self):
        self.lab += 1
        return "L%d" % self.lab

    def reg(self, avoid=()):
        return self.r.choice([x for x in POOL if x not in avoid])

    def cond(self):
        return "" if self.r.random() < 0.45 else self.r.choice(CONDS)

    def word(self):
        r = self.r.random()
        if r < 0.15:
            return self.r.choice([0, 1, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 31, 32, 33, 0xFF, 0x100])
        if r < 0.3:
            return self.r.randrange(0, 64)
        return self.r.getrandbits(32)

    def movimm(self, rd, v):
        self.e("ldr r%d, =0x%08x" % (rd, v))     # (pas de movw / movt sur l'ARMv6K : un pool de litteraux)

    def base(self, rb, span=256):
        # une adresse du tampon, souvent pres d'une limite de page
        if self.r.random() < 0.5:
            off = self.r.randrange(1, BUF_PAGES) * 4096 + self.r.randrange(-span, span)
        else:
            off = self.r.randrange(span + 8, BUF_PAGES * 4096 - span - 8)
        if self.r.random() < 0.7:
            off &= ~3
        self.e("ldr r%d, =buf+%d" % (rb, off))

    def imm8r(self):
        v = self.r.randrange(256)
        rot = self.r.randrange(16) * 2
        return ((v >> rot) | (v << (32 - rot))) & 0xFFFFFFFF if rot else v

    def op2(self):
        k = self.r.random()
        rm = self.reg()
        if k < 0.3:
            return "#%d" % self.imm8r()
        if k < 0.45:
            return "r%d" % rm
        if k < 0.75:
            t = self.r.choice(["lsl", "lsr", "asr", "ror"])
            n = self.r.randrange(1, 32) if t in ("lsl", "ror") else self.r.randrange(1, 33)
            return "r%d, %s #%d" % (rm, t, n)
        if k < 0.8:
            return "r%d, rrx" % rm
        rs = self.reg()
        if self.r.random() < 0.6:
            self.e("mov r%d, #%d" % (rs, self.r.choice([0, 1, 7, 31, 32, 33, 40, 255, self.r.randrange(256)])))
        return "r%d, %s r%d" % (rm, self.r.choice(["lsl", "lsr", "asr", "ror"]), rs)

    # ---- les familles
    def dp(self):
        o = self.r.choice(DP)
        c = self.cond()
        s = "s" if (o in ("tst", "teq", "cmp", "cmn") or self.r.random() < 0.5) else ""
        if o in ("tst", "teq", "cmp", "cmn"):
            ops = "r%d, %s" % (self.reg(), self.op2())
            self.e("%s%s %s" % (o, c, ops))
            return
        if o in ("mov", "mvn"):
            ops = "r%d, %s" % (self.reg(), self.op2())
        else:
            b = self.op2()
            # (PC en Rn : pas avec un decalage par registre, imprevisible, ni une constante, que gas prend pour une adresse)
            rn = "pc" if self.r.random() < 0.03 and b.count("r") < 2 and not b.startswith("#") else "r%d" % self.reg()
            ops = "r%d, %s, %s" % (self.reg(), rn, b)
        self.e("%s%s%s %s" % (o, s, c, ops))

    def mul(self):
        c = self.cond()
        s = "s" if self.r.random() < 0.4 else ""
        k = self.r.randrange(6)
        if k == 0:
            self.e("mul%s%s r%d, r%d, r%d" % (s, c, self.reg(), self.reg(), self.reg()))
        elif k == 1:
            self.e("mla%s%s r%d, r%d, r%d, r%d" % (s, c, self.reg(), self.reg(), self.reg(), self.reg()))
        else:
            lo = self.reg()
            hi = self.reg((lo,))
            o = ["umull", "smull", "umlal", "smlal"][k - 2]
            self.e("%s%s%s r%d, r%d, r%d, r%d" % (o, s, c, lo, hi, self.reg(), self.reg()))

    def mem(self):
        rb = self.reg((14,))
        self.base(rb)
        c = self.cond()
        k = self.r.random()
        mode = self.r.randrange(3)          # 0 decalage, 1 pre avec ecriture, 2 post
        if k < 0.45:
            o = self.r.choice(["ldr", "str", "ldrb", "strb"])
            rd = self.reg((rb,) if mode else ())
            if self.r.random() < 0.5:
                off = "#%s%d" % (self.r.choice(["", "-"]), self.r.randrange(0, 200))
            else:
                rm = self.reg((rb, rd))
                self.e("mov r%d, #%d" % (rm, self.r.randrange(0, 64)))
                off = "%sr%d%s" % (self.r.choice(["", "-"]), rm, self.r.choice(["", ", lsl #2", ", lsr #1", ", asr #1", ", ror #3"]))
        elif k < 0.8:
            o = self.r.choice(["ldrh", "strh", "ldrsh", "ldrsb"])
            rd = self.reg((rb,) if mode else ())
            if self.r.random() < 0.6:
                off = "#%s%d" % (self.r.choice(["", "-"]), self.r.randrange(0, 200))
            else:
                rm = self.reg((rb, rd))
                self.e("mov r%d, #%d" % (rm, self.r.randrange(0, 64)))
                off = "%sr%d" % (self.r.choice(["", "-"]), rm)
        else:
            o = self.r.choice(["ldrd", "strd"])
            rd = self.r.choice([0, 2, 4, 6, 8, 10])
            if rb in (rd, rd + 1):
                rb = self.r.choice([x for x in (0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12) if x not in (rd, rd + 1)])
                self.base(rb)
            off = "#%s%d" % (self.r.choice(["", "-"]), self.r.randrange(0, 200))
            if self.r.random() < 0.3 and mode:
                mode = 0
            rd = "r%d, r%d" % (rd, rd + 1)
            if mode == 0:
                self.e("%s%s %s, [r%d, %s]" % (o, c, rd, rb, off))
            elif mode == 1:
                self.e("%s%s %s, [r%d, %s]!" % (o, c, rd, rb, off))
            else:
                self.e("%s%s %s, [r%d], %s" % (o, c, rd, rb, off))
            return
        if mode == 0:
            self.e("%s%s r%d, [r%d, %s]" % (o, c, rd, rb, off))
        elif mode == 1:
            self.e("%s%s r%d, [r%d, %s]!" % (o, c, rd, rb, off))
        else:
            self.e("%s%s r%d, [r%d], %s" % (o, c, rd, rb, off))

    def block(self):
        rb = self.reg((14,))
        self.base(rb, 80)
        regs = sorted(self.r.sample([x for x in POOL if x != rb], self.r.randrange(1, 8)))
        w = self.r.random() < 0.5
        o = self.r.choice(["ldm", "stm"]) + self.r.choice(["ia", "ib", "da", "db"])
        if not w and self.r.random() < 0.3:
            regs = sorted(set(regs) | {rb})
        self.e("%s%s r%d%s, {%s}" % (o, self.cond(), rb, "!" if w else "", ", ".join("r%d" % x for x in regs)))

    def misc(self):
        k = self.r.randrange(9)
        rd, rm = self.reg(), self.reg()
        c = self.cond()
        if k == 0:
            self.e("clz%s r%d, r%d" % (c, rd, rm))
        elif k == 1:
            self.e("%s%s r%d, r%d" % (self.r.choice(["rev", "rev16", "revsh"]), c, rd, rm))
        elif k == 2:
            self.e("%s%s r%d, r%d, ror #%d" % (self.r.choice(["sxtb", "sxth", "uxtb", "uxth"]), c, rd, rm, self.r.choice([0, 8, 16, 24])))
        elif k == 3:
            self.e("%s%s r%d, r%d, r%d" % (self.r.choice(["sxtab", "sxtah", "uxtab", "uxtah"]), c, rd, self.reg(), rm))
        elif k == 4:   # (a l'interprete dans les recompilateurs)
            o = self.r.choice(["qadd", "qsub", "qdadd", "sel", "uadd8", "usub16", "sadd16", "uqadd8", "shadd8", "uhsub16", "smuad", "smusd", "usad8"])
            self.e("%s%s r%d, r%d, r%d" % (o, c, rd, rm, self.reg()))
        elif k == 5:
            self.e("%s%s r%d, #%d, r%d" % (self.r.choice(["ssat", "usat"]), c, rd, self.r.randrange(1, 32), rm))
        elif k == 6:
            self.e("msr%s cpsr_f, #%d" % (c, self.r.randrange(16) << 28))
        elif k == 7:
            self.e("mrs%s r%d, apsr" % (c, rd))
        else:
            o = self.r.choice(["smlabb", "smlatb", "smlad"])
            self.e("%s%s r%d, r%d, r%d, r%d" % (o, c, rd, rm, self.reg(), self.reg()))

    def excl(self):
        rb = self.reg((14,))
        self.base(rb, 64)
        self.e("bic r%d, r%d, #3" % (rb, rb))
        rd = self.reg((rb,))
        if self.r.random() < 0.8:
            self.e("ldrex r%d, [r%d]" % (rd, rb))
        if self.r.random() < 0.3:
            self.e("add r%d, r%d, #1" % (self.reg((rb,)), self.reg()))
        if self.r.random() < 0.2:
            self.e("clrex")
        rs = self.reg((rb,))
        rt = self.reg((rb, rs))
        self.e("strex r%d, r%d, [r%d]" % (rs, rt, rb))

    def branch(self):
        k = self.r.random()
        l = self.label()
        if k < 0.6:
            self.e("b%s %s" % (self.r.choice(CONDS + ["", ""]), l))
            for _ in range(self.r.randrange(1, 4)):
                self.dp()
            self.out.append(l + ":")
        elif k < 0.8:
            self.e("bl%s sub_%d" % (self.cond(), len(self.subs)))
            self.subs.append(self.r.getrandbits(32))
        else:
            self.e("blx thumb_%d" % len(self.thumbs))
            self.thumbs.append(self.r.getrandbits(32))

    def vfp(self):
        k = self.r.random()
        dbl = self.r.random() < 0.35
        S = lambda: ("d%d" % self.r.randrange(16)) if dbl else ("s%d" % self.r.randrange(32))
        sv = lambda: "s%d" % self.r.randrange(32)
        c = self.cond()
        t = ".f64" if dbl else ".f32"
        if k < 0.12:     # une valeur
            rx = self.reg()
            self.movimm(rx, self.r.choice(FLOATS) if self.r.random() < 0.8 else self.r.getrandbits(32))
            self.e("vmov%s %s, r%d" % (c, sv(), rx))
        elif k < 0.45:
            o = self.r.choice(["vadd", "vsub", "vmul", "vdiv", "vmla", "vmls", "vnmla", "vnmls", "vnmul"])
            self.e("%s%s%s %s, %s, %s" % (o, c, t, S(), S(), S()))
        elif k < 0.55:
            o = self.r.choice(["vabs", "vneg", "vsqrt", "vmov"])
            self.e("%s%s%s %s, %s" % (o, c, t, S(), S()))
        elif k < 0.65:
            o = self.r.choice(["vcmp", "vcmpe"])
            self.e("%s%s%s %s, %s" % (o, c, t, S(), "#0" if self.r.random() < 0.2 else S()))
            self.e("vmrs%s APSR_nzcv, fpscr" % self.cond())
        elif k < 0.8:
            j = self.r.randrange(5)
            d, s = "d%d" % self.r.randrange(16), sv()
            if j == 0:
                self.e("vcvt%s.f64.f32 %s, %s" % (c, d, s))
            elif j == 1:
                self.e("vcvt%s.f32.f64 %s, %s" % (c, s, d))
            elif j == 2:
                self.e("vcvt%s%s.%s32 %s, %s" % (c, t, self.r.choice("su"), d if dbl else sv(), s))
            else:
                r = self.r.choice(["", "r"])
                self.e("vcvt%s%s.%s32%s %s, %s" % (r, c, self.r.choice("su"), t, s, d if dbl else sv()))
        elif k < 0.88:
            j = self.r.randrange(3)
            if j == 0:
                self.e("vmov%s r%d, %s" % (c, self.reg(), sv()))
            elif j == 1:
                a = self.reg()
                self.e("vmov%s %s, r%d, r%d" % (c, "d%d" % self.r.randrange(16), a, self.reg((a,))))
            else:
                a = self.reg()
                self.e("vmov%s r%d, r%d, %s" % (c, a, self.reg((a,)), "d%d" % self.r.randrange(16)))
        elif k < 0.97:
            rb = self.reg((14,))
            self.base(rb, 160)
            self.e("bic r%d, r%d, #3" % (rb, rb))
            j = self.r.randrange(3)
            if j < 2:
                self.e("%s%s %s, [r%d, #%s%d]" % (self.r.choice(["vldr", "vstr"]), c, S(), rb, self.r.choice(["", "-"]), 4 * self.r.randrange(0, 30)))
            else:
                n = self.r.randrange(1, 6)
                p = "d" if dbl else "s"
                f = self.r.randrange((16 if dbl else 32) - n)
                regs = "%s%d" % (p, f) if n == 1 else "%s%d-%s%d" % (p, f, p, f + n - 1)
                o = self.r.choice(["vldmia", "vstmia", "vldmdb", "vstmdb"])
                self.e("%s%s r%d%s, {%s}" % (o, c, rb, "!" if o.endswith("db") or self.r.random() < 0.5 else "", regs))
        else:            # (vecteurs courts : l'interprete seul)
            rx = self.reg()
            ln = self.r.randrange(1, 4)
            self.e("vmrs r%d, fpscr" % rx)
            self.e("bic r%d, r%d, #0x00370000" % (rx, rx))
            self.e("bic r%d, r%d, #0x9F" % (rx, rx))
            self.e("orr r%d, r%d, #%d" % (rx, rx, ln << 16))
            self.e("vmsr fpscr, r%d" % rx)
            self.e("%s.f32 s%d, s%d, s%d" % (self.r.choice(["vadd", "vmul", "vmla"]), 8 + self.r.randrange(8), self.r.randrange(32), self.r.randrange(32)))
            self.e("bic r%d, r%d, #0x00370000" % (rx, rx))
            self.e("vmsr fpscr, r%d" % rx)

    def body(self, n):
        last = len(self.out)
        fam = [(self.dp, 30), (self.mul, 6), (self.mem, 16), (self.block, 5), (self.misc, 6), (self.excl, 2), (self.branch, 6), (self.vfp, 22)]
        tot = sum(w for _, w in fam)
        for _ in range(n):
            x = self.r.randrange(tot)
            for f, w in fam:
                if x < w:
                    f()
                    break
                x -= w
            if len(self.out) - last > 150:
                l = self.label()
                self.e("b %s" % l)
                self.e(".ltorg")
                self.out.append(l + ":")
                last = len(self.out)

    def thumb(self, i, seed):
        r = random.Random(seed)
        L = lambda: r.randrange(8)
        o = ["\t.thumb", "\t.thumb_func", "thumb_%d:" % i]
        pushed = r.random() < 0.5
        if pushed:
            o.append("\tpush {r4, lr}")
        for _ in range(r.randrange(4, 24)):
            k = r.random()
            if k < 0.35:
                op = r.choice(["ands", "eors", "lsls", "lsrs", "asrs", "adcs", "sbcs", "rors", "tst", "cmp", "cmn", "orrs", "muls", "bics", "mvns"])
                o.append("\t%s r%d, r%d" % (op, L(), L()) if op != "muls" else "\tmuls r%d, r%d" % (L(), L()))
            elif k < 0.5:
                op = r.choice(["lsls", "lsrs", "asrs"])
                o.append("\t%s r%d, r%d, #%d" % (op, L(), L(), r.randrange(1, 32)))
            elif k < 0.6:
                op = r.choice(["adds", "subs"])
                o.append("\t%s r%d, r%d, %s" % (op, L(), L(), ("#%d" % r.randrange(8)) if r.random() < 0.5 else "r%d" % L()))
            elif k < 0.68:
                op = r.choice(["movs", "cmp", "adds", "subs"])
                x = L()
                o.append("\t%s r%d, #%d" % (op, x, r.randrange(256)) if op in ("movs", "cmp") else "\t%s r%d, #%d" % (op, x, r.randrange(256)))
            elif k < 0.73:
                op = r.choice(["add", "mov", "cmp"])
                hi = r.choice([8, 9, 10, 11, 12])
                if r.random() < 0.5:
                    o.append("\t%s r%d, r%d" % (op, L(), hi))
                else:
                    o.append("\t%s r%d, r%d" % (op, hi, L()))
            elif k < 0.87:
                o.append("\tldr r7, =buf+%d" % (r.randrange(1, BUF_PAGES) * 4096 + r.randrange(-120, 120) & ~3))
                j = r.randrange(5)
                if j == 0:
                    o.append("\t%s r%d, [r7, #%d]" % (r.choice(["ldr", "str"]), L() % 7, 4 * r.randrange(32)))
                elif j == 1:
                    o.append("\t%s r%d, [r7, #%d]" % (r.choice(["ldrb", "strb"]), L() % 7, r.randrange(32)))
                elif j == 2:
                    o.append("\t%s r%d, [r7, #%d]" % (r.choice(["ldrh", "strh"]), L() % 7, 2 * r.randrange(32)))
                elif j == 3:
                    o.append("\tmovs r6, #%d" % r.randrange(64))
                    o.append("\t%s r%d, [r7, r6]" % (r.choice(["ldr", "str", "ldrb", "strb", "ldrh", "strh", "ldrsb", "ldrsh"]), L() % 6))
                else:
                    regs = sorted(r.sample(range(7), r.randrange(1, 5)))
                    o.append("\t%s r7!, {%s}" % (r.choice(["ldmia", "stmia"]), ", ".join("r%d" % x for x in regs)))
            elif k < 0.92:
                o.append("\t%s r%d, r%d" % (r.choice(["sxtb", "sxth", "uxtb", "uxth", "rev", "rev16", "revsh"]), L(), L()))
            elif k < 0.96:
                o.append("\tldr r%d, =0x%08x" % (L(), r.getrandbits(32)))
            else:
                self.lab += 1
                l = "T%d" % self.lab
                o.append("\tb%s %s" % (r.choice(CONDS + [""]), l))
                o.append("\tadds r%d, #1" % L())
                o.append(l + ":")
        o.append("\tpop {r4, pc}" if pushed else "\tbx lr")
        o.append("\t.ltorg")
        o.append("\t.arm")
        return o

    def sub(self, i, seed):
        save = self.out, self.r
        self.out, self.r = [], random.Random(seed)
        self.out.append("sub_%d:" % i)
        self.e("push {r4, lr}")
        fam = [(self.dp, 5), (self.mul, 1), (self.mem, 2), (self.vfp, 2)]
        for _ in range(self.r.randrange(2, 10)):
            f = self.r.choice([f for f, w in fam for _ in range(w)])
            f()
        self.e(self.r.choice(["pop {r4, pc}", "pop {r4, lr}\n\tbx lr"]))
        o = self.out
        self.out, self.r = save
        return o

    def program(self, n):
        o = ["\t.syntax unified", "\t.arch armv6k", "\t.fpu vfp", "\t.arm",
             "\t.section .text.start, \"ax\"", "\t.global _start", "_start:"]
        self.out = []
        for x in range(13):
            self.movimm(x, self.word())
        self.movimm(14, self.word())
        for i in range(16):
            self.movimm(0, self.r.choice(FLOATS) if self.r.random() < 0.6 else self.r.getrandbits(32))
            self.movimm(1, self.r.choice(FLOATS) if self.r.random() < 0.6 else self.r.getrandbits(32))
            self.e("vmov d%d, r0, r1" % i)
        self.movimm(0, self.r.choice(FPSCRS))
        self.e("vmsr fpscr, r0")
        self.e("msr cpsr_f, #%d" % (self.r.randrange(16) << 28))
        self.movimm(0, self.word())
        self.movimm(1, self.word())
        self.out.append("body:")
        self.body(n)
        # le tour : l'etat range, puis le compteur en memoire
        self.e("str r0, [sp, #-8]!")
        self.e("ldr r0, =dumpptr")
        self.e("ldr r0, [r0]")
        self.e("stmia r0!, {r1-r12, r14}")
        self.e("ldr r1, [sp], #8")
        self.e("str r1, [r0], #4")
        self.e("mrs r1, apsr")
        self.e("str r1, [r0], #4")
        self.e("vmrs r1, fpscr")
        self.e("str r1, [r0], #4")
        self.e("mov r1, #0")          # (ses bits cumulatifs ne vont pas plus loin : compares a part)
        self.e("vstmia r0!, {d0-d15}")
        self.e("ldr r1, =dumpptr")
        self.e("str r0, [r1]")
        self.e("ldr r0, [r1, #4]")
        self.e("subs r0, r0, #1")
        self.e("str r0, [r1, #4]")
        self.e("bne body")
        # la sortie : FUZZ, les tours, le tampon
        self.e("ldr r0, =magic")
        self.e("mov r1, #4")
        self.e("svc 0x3D")
        for a, b in (("dump", "dumpptr_end"), ("buf", "buf_end")):
            l = self.label()
            self.e("ldr r4, =%s" % a)
            if a == "dump":
                self.e("ldr r5, =dumpptr")
                self.e("ldr r5, [r5]")
            else:
                self.e("ldr r5, =%s" % b)
            self.out.append(l + ":")
            self.e("sub r6, r5, r4")
            self.e("cmp r6, #1024")
            self.e("movhi r6, #1024")
            self.e("mov r0, r4")
            self.e("mov r1, r6")
            self.e("svc 0x3D")
            self.e("add r4, r4, r6")
            self.e("cmp r4, r5")
            self.e("blo %s" % l)
        self.e("svc 0x03")
        self.out.append("1:\tb 1b")
        self.e(".ltorg")
        o += self.out
        o.append("\t.text")
        for i, s in enumerate(self.subs):
            o += self.sub(i, s)
            o.append("\t.ltorg")
        for i, s in enumerate(self.thumbs):
            o += self.thumb(i, s)
        o += ["\t.section .rodata", "magic:\t.ascii \"FUZZ\"",
              "\t.data", "\t.balign 4096", "dumpptr:\t.word dump", "count:\t.word %d" % ITER, "\t.balign 4096", "buf:"]
        rr = random.Random(self.r.getrandbits(32))
        for i in range(0, BUF_PAGES * 1024, 8):
            o.append("\t.word " + ", ".join("0x%08x" % rr.getrandbits(32) for _ in range(8)))
        o += ["buf_end:", "dump:", "\t.space %d" % (ITER * 48 * 4 + 64), "dumpptr_end:"]
        return "\n".join(o) + "\n"


LD = """ENTRY(_start)
PHDRS { text PT_LOAD FLAGS (5); rodata PT_LOAD FLAGS (4); data PT_LOAD FLAGS (6); }
SECTIONS {
 . = 0x00100000;
 .text : { *(.text.start) *(.text*) } :text
 . = ALIGN (0x1000);
 .rodata : { *(.rodata*) } :rodata
 . = ALIGN (0x1000);
 .data : { *(.data*) } :data
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) *(.note*) }
}
"""


def build(seed, d, n):
    s = os.path.join(d, "f%d.S" % seed)
    elf = os.path.join(d, "f%d.elf" % seed)
    open(s, "w").write(Gen(seed).program(n))
    ld = os.path.join(d, "fuzz.ld")
    if not os.path.exists(ld):
        open(ld, "w").write(LD)
    subprocess.check_call(["arm-none-eabi-gcc", "-march=armv6k", "-mfloat-abi=hard", "-mfpu=vfp", "-nostdlib", "-T", ld,
                           "-Wl,--build-id=none", "-Wl,-z,max-page-size=0x1000", s, "-o", elf])
    return elf


def result(cmd, elf):
    p = subprocess.run(cmd.replace("{elf}", elf), shell=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=600)
    e = p.stderr
    i = e.find(b"FUZZ")
    if i < 0:
        return None, e[-400:].decode("latin-1")
    return e[i + 4:i + 4 + ITER * 48 * 4 + BUF_PAGES * 4096], ""


def compare(a, b):
    # les mots des tours, FPSCR sans ses bits cumulatifs (a part), puis le tampon
    wa = [int.from_bytes(a[i:i + 4], "little") for i in range(0, len(a) - 3, 4)]
    wb = [int.from_bytes(b[i:i + 4], "little") for i in range(0, len(b) - 3, 4)]
    names = ["r%d" % x for x in range(1, 13)] + ["r14", "r0", "cpsr", "fpscr"] + ["s%d" % x for x in range(32)]
    hard, sticky = [], 0
    for i in range(max(len(wa), len(wb))):
        x = wa[i] if i < len(wa) else None
        y = wb[i] if i < len(wb) else None
        if x == y:
            continue
        if i < ITER * 48:
            nm = "tour %d %s" % (i // 48, names[i % 48])
            if names[i % 48] == "fpscr" and x is not None and y is not None and (x ^ y) & ~0x9F == 0:
                sticky += 1
                if os.environ.get("FUZZ_STICKY"):
                    hard.append("(%s : %08x / %08x)" % (nm, x, y))
                continue
        else:
            nm = "buf+%d" % ((i - ITER * 48) * 4)
        hard.append("%s : %s / %s" % (nm, "%08x" % x if x is not None else "-", "%08x" % y if y is not None else "-"))
    return hard, sticky


def main():
    a = sys.argv[1:]
    if a and a[0] == "--gen":
        open(a[2], "w").write(Gen(int(a[1])).program(int(a[3]) if len(a) > 3 else 120))
        return
    seeds, out, n, keep = "1-50", None, 120, False
    cmds = []
    i = 0
    while i < len(a):
        if a[i] == "--seeds":
            seeds = a[i + 1]; i += 2
        elif a[i] == "--out":
            out = a[i + 1]; i += 2
        elif a[i] == "--n":
            n = int(a[i + 1]); i += 2
        elif a[i] == "--keep":
            keep = True; i += 1
        else:
            cmds.append(a[i]); i += 1
    lo, hi = (int(x) for x in seeds.split("-")) if "-" in seeds else (int(seeds), int(seeds))
    out = out or os.path.join(os.environ.get("TMPDIR", "/tmp"), "fuzz_n3ds")
    os.makedirs(out, exist_ok=True)
    bad, stick = 0, 0
    for seed in range(lo, hi + 1):
        elf = build(seed, out, n)
        res = [result(c, elf) for c in cmds]
        if res[0][0] is None:
            print("graine %d : %s ne finit pas : %s" % (seed, cmds[0], res[0][1]))
            bad += 1
            continue
        for c, (r, err) in zip(cmds[1:], res[1:]):
            if r is None:
                print("graine %d : %s ne finit pas : %s" % (seed, c, err))
                bad += 1
                continue
            hard, sticky = compare(res[0][0], r)
            stick += sticky
            if hard:
                bad += 1
                print("graine %d : %s differe (%d mots) : %s" % (seed, c, len(hard), "; ".join(hard[:6])))
        if not keep:
            for f in ("f%d.S" % seed, "f%d.elf" % seed):
                try:
                    os.remove(os.path.join(out, f))
                except OSError:
                    pass
    print("%d graines, %d ecarts, %d FPSCR differant par les seuls bits cumulatifs" % (hi - lo + 1, bad, stick))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
