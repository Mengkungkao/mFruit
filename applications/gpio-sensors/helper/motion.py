"""How a sensor that measures acceleration and turning is held.

The gyro says how it turns, fast and smooth, but it drifts; gravity says where
down is, but only while the sensor is not shaken. Attitude goes by the gyro, and
lets gravity put it right a little each time (a Mahony filter). Nothing says
where north is: the heading is counted from where it began, and drifts."""

from math import hypot, radians

# How fast gravity puts it right: a tilt that is wrong halves in a third of a second.
PULL = 2.0


class Attitude:
    """The turn from the sensor to the room, as a quaternion (w, x, y, z)."""

    def __init__(self):
        self._q = None

    def add(self, accel, gyro, seconds):
        """Acceleration in g, turning in degrees a second, and the time since
        the last one. Gives the quaternion."""
        size = hypot(*accel)
        # Near 1 g, it is gravity and little else.
        down = [a / size for a in accel] if 0.7 < size < 1.3 else None
        if self._q is None:
            self._q = _upright(down) if down else (1.0, 0.0, 0.0, 0.0)
            return self._q
        w, x, y, z = self._q
        gx, gy, gz = (radians(g) for g in gyro)
        if down:
            ax, ay, az = down
            # Where up should be, as the sensor sees it.
            ux, uy, uz = 2 * (x * z - w * y), 2 * (w * x + y * z), 1 - 2 * (x * x + y * y)
            gx += PULL * (ay * uz - az * uy)
            gy += PULL * (az * ux - ax * uz)
            gz += PULL * (ax * uy - ay * ux)
        half = seconds / 2
        q = (w - half * (x * gx + y * gy + z * gz), x + half * (w * gx + y * gz - z * gy),
             y + half * (w * gy - x * gz + z * gx), z + half * (w * gz + x * gy - y * gx))
        size = hypot(*q)
        self._q = tuple(n / size for n in q)
        return self._q


def _upright(up):
    """The shortest turn that brings this direction up."""
    ax, ay, az = up
    if az < -0.9999:
        return (0.0, 1.0, 0.0, 0.0)
    q = (1 + az, ay, -ax, 0.0)
    size = hypot(*q)
    return tuple(n / size for n in q)


def calibrate(samples):
    """What to take off each of the six numbers, from samples of a sensor that
    lies still and flat: it should say 0, 0 and 1 g, and that it does not turn.
    Or why it cannot be told: "moved" or "tilted"."""
    columns = list(zip(*samples))
    for column, much in zip(columns, (0.1, 0.1, 0.1, 5, 5, 5)):
        if max(column) - min(column) > much:
            return None, "moved"
    x, y, z, *turning = (sum(column) / len(column) for column in columns)
    if z < 0.8 or hypot(x, y) > 0.25:
        return None, "tilted"
    return tuple(round(n, 3) + 0.0 for n in (x, y, z - 1, *turning)), ""
