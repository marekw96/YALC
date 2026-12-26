class Christmas(YALCAnimation):
    def __init__(self):
        n = self.getNumberOfPixels()
        self.n = n
        self.c = [[220, 22, 16], [255, 168, 36], [18, 155, 36], [255, 232, 190]]
        self.us = 0
        self.seed = 12345
        self.wp = 0
        # Center stride-4 bulbs symmetrically (17 bulbs on 65 LEDs).
        self.off = ((n - 1) % 4) // 2 if n > 1 else 0
        nb = ((n - 1 - self.off) // 4) + 1 if n > 0 else 0
        self.nb = nb
        self.bp = [0] * nb
        self.bs = [0] * nb
        for i in range(nb):
            self.bp[i] = (self._rnd() & 1023) << 10
            self.bs[i] = 180 + (self._rnd() % 140)
        self.sp = [-1, -1, -1]
        self.sa = [0, 0, 0]
        self.sd = [900, 900, 900]
        self.st = 0
        self.ca = 0
        self.cd = 1
        self.cp = 0
        self.cw = 1200
        self.cs = 0
        self._draw()

    def name(self):
        return "Christmas"

    def getParameters(self):
        return [
            ColorParameter("red", self.c[0]),
            ColorParameter("gold", self.c[1]),
            ColorParameter("green", self.c[2]),
            ColorParameter("snow", self.c[3]),
        ]

    def setParameter(self, name, value):
        m = ("red", "gold", "green", "snow")
        for i in range(4):
            if name == m[i]:
                self.c[i] = value
                break
        self._draw()

    def _rnd(self):
        # 16-bit LCG avoids 32-bit bignum heap allocation.
        self.seed = (self.seed * 75 + 74) % 65537
        return self.seed

    def _sm(self, p):
        t = p & 1023
        if t >= 512:
            t = 1023 - t
        x = t >> 1
        return (x * x * (765 - (x << 1))) >> 16

    def _draw(self):
        n = self.n
        c = self.c
        gn = c[2]
        gd = c[1]
        sn = c[3]
        off = self.off
        nb = self.nb
        wp = self.wp >> 10
        ca = self.ca
        cp = self.cp
        cd = self.cd
        for i in range(n):
            bl = 20 + ((self._sm(wp + i * 32) * 28) >> 8)
            r = (gn[0] * bl) >> 8
            g = (gn[1] * bl) >> 8
            b = (gn[2] * bl) >> 8
            rel = i - off
            bi = -1
            halo = 0
            if rel >= 0:
                q = rel // 4
                rm = rel - q * 4
                if rm == 0 and q < nb:
                    bi = q
                elif rm == 1 and q < nb:
                    bi = q
                    halo = 1
                elif rm == 3 and q + 1 < nb:
                    bi = q + 1
                    halo = 1
            elif i == off - 1 and nb > 0:
                bi = 0
                halo = 1
            if bi >= 0:
                bc = c[bi % 3]
                sm = self._sm(self.bp[bi] >> 10)
                lv = (18 + ((sm * 42) >> 8)) if halo else (85 + ((sm * 170) >> 8))
                r += (bc[0] * lv) >> 8
                g += (bc[1] * lv) >> 8
                b += (bc[2] * lv) >> 8
            for s in range(3):
                if self.sp[s] == i:
                    a = self.sa[s]
                    d = self.sd[s]
                    pk = d >> 2
                    lv = (a * 210) // (pk or 1) if a < pk else ((d - a) * 210) // ((d - pk) or 1)
                    r += (sn[0] * lv) >> 8
                    g += (sn[1] * lv) >> 8
                    b += (sn[2] * lv) >> 8
            if ca:
                px = i << 4
                ds = (cp - px) if cd > 0 else (px - cp)
                if -16 <= ds <= 104:
                    tl = ((16 + ds) * 195) // 16 if ds < 0 else ((104 - ds) * 195) // 104
                    r += (gd[0] * tl) >> 8
                    g += (gd[1] * tl) >> 8
                    b += (gd[2] * tl) >> 8
                if -18 <= ds <= 24:
                    cr = ((18 + ds) * 200) // 18 if ds < 0 else ((24 - ds) * 200) // 24
                    r += (sn[0] * cr) >> 8
                    g += (sn[1] * cr) >> 8
                    b += (sn[2] * cr) >> 8
            if r > 255:
                r = 255
            if g > 255:
                g = 255
            if b > 255:
                b = 255
            self.setPixelColor(i, r, g, b)

    def periodic(self, timeElapsedInUs):
        tot = self.us + int(timeElapsedInUs)
        dt = tot // 1000
        self.us = tot - dt * 1000
        if dt <= 0:
            return
        if dt > 200:
            dt = 200
        self.wp = (self.wp + dt * 85) & 0xFFFFF
        for i in range(self.nb):
            self.bp[i] = (self.bp[i] + dt * self.bs[i]) & 0xFFFFF
        for s in range(3):
            if self.sp[s] >= 0:
                self.sa[s] += dt
                if self.sa[s] >= self.sd[s]:
                    self.sp[s] = -1
        self.st += dt
        if self.st >= 300 and self.n > 1:
            self.st -= 300
            for s in range(3):
                if self.sp[s] < 0:
                    p = self._rnd() % self.n
                    if (p - self.off) % 4 != 0:
                        self.sp[s] = p
                        self.sa[s] = 0
                        self.sd[s] = 750 + (self._rnd() % 650)
                    break
        if self.ca:
            self.cs += dt
            st = self.cs // 6
            if st > 0:
                self.cs -= st * 6
                self.cp += st * self.cd
                mx = ((self.n - 1) << 4) + 128
                if (self.cd > 0 and self.cp > mx) or (self.cd < 0 and self.cp < -128):
                    self.ca = 0
                    self.cd = -self.cd
                    self.cw = 2400
        else:
            self.cw -= dt
            if self.cw <= 0:
                self.ca = 1
                self.cs = 0
                self.cp = -64 if self.cd > 0 else ((self.n - 1) << 4) + 64
        self._draw()


def create():
    return Christmas()
