class ChristmasFlash(YALCAnimation):
    def __init__(self):
        self.n = self.getNumberOfPixels()
        self.colors = [
            [255, 0, 0],
            [0, 220, 30],
            [255, 190, 0],
            [255, 255, 255],
        ]
        # 5-LED blocks split 65 LEDs into 13 even ~23 cm segments.
        self.block_size = 5
        self.step_us = 250000
        self.elapsed_us = 0
        self.phase = 0
        self._render()

    def name(self):
        return "ChristmasFlash"

    def getParameters(self):
        return [
            ColorParameter("red", self.colors[0]),
            ColorParameter("green", self.colors[1]),
            ColorParameter("gold", self.colors[2]),
            ColorParameter("white", self.colors[3]),
        ]

    def setParameter(self, name, value):
        names = ("red", "green", "gold", "white")
        for i in range(4):
            if name == names[i]:
                self.colors[i] = value
                break
        self._render()

    def _render(self):
        bs = self.block_size
        phase = self.phase
        colors = self.colors
        for i in range(self.n):
            c = colors[((i // bs) + phase) % 4]
            self.setPixelColor(i, c[0], c[1], c[2])

    def periodic(self, timeElapsedInUs):
        self.elapsed_us += int(timeElapsedInUs)
        steps = self.elapsed_us // self.step_us
        if steps > 0:
            self.elapsed_us -= steps * self.step_us
            self.phase = (self.phase + steps) % 4
            self._render()


def create():
    return ChristmasFlash()
