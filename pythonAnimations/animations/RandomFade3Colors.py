class RandomFade3Colors(YALCAnimation):
    FULL_PROGRESS = 65536
    MIN_SPEED = 44
    SPEED_RANGE = 29
    MIN_SPAWN_MS = 25
    MAX_SPAWN_MS = 450
    SPAWN_SCALE_MS = 4500
    MAX_DT_MS = 200
    PICK_ATTEMPTS = 8

    def __init__(self):
        self.n = self.getNumberOfPixels()
        self.colors = [[255, 0, 0], [0, 255, 0], [0, 0, 255]]
        self.seed = 12345
        self.us = 0
        self.spawn_ms = self._calc_spawn_ms(self.n)
        self.spawn_timer = 0
        self.col = [self._rnd() % 3 for _ in range(self.n)]
        self.prog = [0] * self.n
        self.spd = [0] * self.n
        self._draw_all()

    def name(self):
        return "RandomFade3Colors"

    def getParameters(self):
        return [
            ColorParameter("color_1", self.colors[0]),
            ColorParameter("color_2", self.colors[1]),
            ColorParameter("color_3", self.colors[2]),
        ]

    def setParameter(self, name, value):
        if name == "color_1":
            self.colors[0] = value
        elif name == "color_2":
            self.colors[1] = value
        elif name == "color_3":
            self.colors[2] = value
        self._draw_all()

    def _calc_spawn_ms(self, n):
        if n <= 0:
            return self.MAX_SPAWN_MS
        ms = self.SPAWN_SCALE_MS // n
        if ms < self.MIN_SPAWN_MS:
            return self.MIN_SPAWN_MS
        if ms > self.MAX_SPAWN_MS:
            return self.MAX_SPAWN_MS
        return ms

    def _rnd(self):
        # 16-bit LCG avoids 32-bit bignum heap allocation.
        self.seed = (self.seed * 75 + 74) % 65537
        return self.seed

    def _draw_pixel(self, idx):
        c1 = self.colors[self.col[idx]]
        prog = self.prog[idx]
        if prog == 0:
            self.setPixelColor(idx, c1[0], c1[1], c1[2])
            return
        c2 = self.colors[(self.col[idx] + 1) % 3]
        t = prog >> 8
        # Cubic smoothstep scaled to 0..255 with integer math.
        e = (t * t * (765 - (t << 1))) >> 16
        inv = 256 - e
        r = (c1[0] * inv + c2[0] * e) >> 8
        g = (c1[1] * inv + c2[1] * e) >> 8
        b = (c1[2] * inv + c2[2] * e) >> 8
        self.setPixelColor(idx, r, g, b)

    def _draw_all(self):
        for i in range(self.n):
            self._draw_pixel(i)

    def _spawn_pixel(self):
        for _ in range(self.PICK_ATTEMPTS):
            idx = self._rnd() % self.n
            if self.prog[idx] == 0:
                self.prog[idx] = 1
                self.spd[idx] = self.MIN_SPEED + (self._rnd() % self.SPEED_RANGE)
                return

    def periodic(self, timeElapsedInUs):
        if self.n <= 0:
            return
        tot = self.us + int(timeElapsedInUs)
        dt = tot // 1000
        self.us = tot - dt * 1000
        if dt <= 0:
            return
        if dt > self.MAX_DT_MS:
            dt = self.MAX_DT_MS

        self.spawn_timer += dt
        while self.spawn_timer >= self.spawn_ms:
            self.spawn_timer -= self.spawn_ms
            self._spawn_pixel()

        for i in range(self.n):
            prog = self.prog[i]
            if prog == 0:
                continue
            prog += dt * self.spd[i]
            if prog >= self.FULL_PROGRESS:
                self.col[i] = (self.col[i] + 1) % 3
                self.prog[i] = 0
            else:
                self.prog[i] = prog
            self._draw_pixel(i)


def create():
    return RandomFade3Colors()
