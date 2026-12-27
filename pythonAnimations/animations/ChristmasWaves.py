class ChristmasWaves(YALCAnimation):
    def __init__(self):
        self.n = self.getNumberOfPixels()
        self.colors = [
            [255, 0, 0],
            [255, 175, 0],
            [255, 240, 210],
            [0, 210, 30],
        ]
        # Drive the front in 1/16-LED units with a 3-LED soft edge.
        self.edge = 48
        self.sweep_ms = 1800
        self.hold_ms = 350
        self.us_rem = 0
        self.ms = 0
        self.holding = False
        self.dir = 1
        self.prev_idx = 3
        self.curr_idx = 0
        self._render()

    def name(self):
        return "ChristmasWaves"

    def getParameters(self):
        return [
            ColorParameter("red", self.colors[0]),
            ColorParameter("gold", self.colors[1]),
            ColorParameter("white", self.colors[2]),
            ColorParameter("green", self.colors[3]),
        ]

    def setParameter(self, name, value):
        names = ("red", "gold", "white", "green")
        for i in range(4):
            if name == names[i]:
                self.colors[i] = value
                break
        self._render()

    def _render(self):
        n = self.n
        if n <= 0:
            return
        old = self.colors[self.prev_idx]
        new = self.colors[self.curr_idx]
        if self.holding:
            for i in range(n):
                self.setPixelColor(i, new[0], new[1], new[2])
            return

        edge = self.edge
        total = ((n - 1) << 4) + edge
        head = (self.ms * total) // self.sweep_ms
        # Map progress along the strip from either end.
        for i in range(n):
            px = (i if self.dir > 0 else (n - 1 - i)) << 4
            dist = head - px
            if dist <= 0:
                self.setPixelColor(i, old[0], old[1], old[2])
            elif dist >= edge:
                self.setPixelColor(i, new[0], new[1], new[2])
            else:
                r = (old[0] * (edge - dist) + new[0] * dist) // edge
                g = (old[1] * (edge - dist) + new[1] * dist) // edge
                b = (old[2] * (edge - dist) + new[2] * dist) // edge
                self.setPixelColor(i, r, g, b)

    def periodic(self, timeElapsedInUs):
        tot = self.us_rem + int(timeElapsedInUs)
        dt = tot // 1000
        self.us_rem = tot - dt * 1000
        if dt <= 0:
            return
        self.ms += dt
        if self.holding:
            if self.ms >= self.hold_ms:
                self.ms -= self.hold_ms
                self.holding = False
                self.dir = -self.dir
                self.prev_idx = self.curr_idx
                self.curr_idx = (self.curr_idx + 1) % 4
        else:
            if self.ms >= self.sweep_ms:
                self.ms -= self.sweep_ms
                self.holding = True
        self._render()


def create():
    return ChristmasWaves()
