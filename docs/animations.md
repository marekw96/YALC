# YALC Animation Scripts

Guide and API reference for writing MicroPython animation scripts.

## Minimal Animation

`YALCAnimation`, `ColorParameter`, and `Input` are available globally without imports. Subclass `YALCAnimation` and define a module-level `create()` function returning an instance:

```python
class SolidRed(YALCAnimation):
    def name(self):
        return "SolidRed"

    def periodic(self, timeElapsedInUs):
        for i in range(self.getNumberOfPixels()):
            self.setPixelColor(i, 255, 0, 0)

def create():
    return SolidRed()
```

## Lifecycle

1. Call `create()` to instantiate the animation.
2. Call `name()` to read the display name.
3. Call `getParameters()` and `getInputs()` to discover configurable options.
4. Apply saved parameter values via `setParameter(name, value)`.
5. Call `periodic(timeElapsedInUs)` and `handleInput(name, value)` repeatedly.

Pixels keep their previous values between `periodic()` calls until overwritten.

## `YALCAnimation` API

| Method | Default | Description |
|---|---|---|
| `name(self)` | `"Unnamed animation"` | Returns the animation display name (`str`). |
| `getNumberOfPixels(self)` | LED count | Returns the total LED count (`int`). |
| `periodic(self, timeElapsedInUs)` | no-op | Advances animation state by `timeElapsedInUs` microseconds (`int`). |
| `setPixelColor(self, id, r, g, b)` | writes pixel | Sets pixel `id` to RGB values `0..255`. |
| `getParameters(self)` | `[]` | Returns a list of `ColorParameter` objects. |
| `setParameter(self, name, value)` | no-op | Updates parameter `name`. For color parameters, `value` is `[r, g, b]`. |
| `getInputs(self)` | `[]` | Returns a list of `Input` objects. |
| `handleInput(self, name, value)` | no-op | Receives updates for registered input `name`. |

## Helper Classes

### `ColorParameter`

```python
ColorParameter(name, defaultColor)
```

- `name`: parameter identifier (`str`).
- `defaultColor`: 3-element RGB list (`[r, g, b]`, values `0..255`).
- Updates arrive through `setParameter(name, [r, g, b])`.

### `Input`

```python
Input(name, type)
```

- `name`: input identifier (`str`).
- `type`: one of the constants below:

| Constant | Value | Description |
|---|---|---|
| `Input.INVALID` | `0` | Invalid input type. |
| `Input.DIGITAL` | `1` | Digital input (`0` or `1`). |
| `Input.ANALOG` | `2` | Analog input. |
| `Input.RAW` | `3` | Raw input. |

- Updates arrive through `handleInput(name, value)`.

## Runtime Environment

- Heap size: **32 KB**.
- Available modules: `builtins`, `gc`, `random` (`MICROPY_PY_RANDOM`, `MICROPY_PY_OS_URANDOM`, and `MICROPY_PY_RANDOM_EXTRA_FUNCS` enabled in `mpconfigport.h`).
- Unavailable modules: `os`, `sys`.
- Floating-point numbers use 32-bit floats.
- `print()` output routes through VM stdout hooks and is captured per frame in MCP simulation.
- Keep scripts under ~11 KB for Pico W upload. `WebServer` caps the full HTTP request at 12,287 bytes (`char payload[12*1024]`), including headers and URL-encoded form data.

## Reference Scripts

- [MyAnimation.py](https://github.com/marekw96/YALC/blob/YALC2/pythonAnimations/animations/MyAnimation.py): cycling pixel fill.
- [FallingStar.py](https://github.com/marekw96/YALC/blob/YALC2/pythonAnimations/animations/FallingStar.py): fading trail.
- [SolidColor.py](https://github.com/marekw96/YALC/blob/YALC2/pythonAnimations/animations/SolidColor.py): single `ColorParameter`.
- [Chasing.py](https://github.com/marekw96/YALC/blob/YALC2/pythonAnimations/animations/Chasing.py): dynamic parameter list.
- [InputExample.py](https://github.com/marekw96/YALC/blob/YALC2/pythonAnimations/animations/InputExample.py): minimal digital input.
- [SensorBottomToTop.py](https://github.com/marekw96/YALC/blob/YALC2/pythonAnimations/animations/SensorBottomToTop.py): state machine combining `ColorParameter` and `Input`.
