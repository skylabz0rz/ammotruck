"""Build Dirt Town's native mesh assets with the SDK OBJ converter."""

from math import cos, hypot, pi, radians, sin, tau
from pathlib import Path
import sys
from tempfile import TemporaryDirectory


class Mesh:
    def __init__(self, scale=1.0):
        self.lines = ["o body"]
        self.vertices = 0
        self.normals = 0
        self.scale = scale
        self.depth_scale = 1.0
        self.depth_origin = 0.0
        self.pivots = {}
        self.parents = {}
        self.markers = {}
        self.nodes = {}

    def part(self, name, pivot=None, parent=None):
        self.lines.append(f"o {name}")
        if pivot is not None:
            self.pivots[name] = pivot
        if parent is not None:
            self.parents[name] = parent

    def hinge(self, name, pivot, axis):
        self.part(name, pivot, "body")
        self.markers[f"{name}_axis"] = (name, axis)

    def node(self, name, pivot, parent):
        self.nodes[name] = pivot
        self.pivots[name] = pivot
        self.parents[name] = parent
        self.markers[f"{name}_axis"] = (name, (.13, 0, 0))

    def face(self, points, color, normals=None):
        self.lines.append(f"usemtl paint_{color}")
        for x, y, z in points:
            z = self.depth_origin + (z - self.depth_origin) * self.depth_scale
            self.lines.append(f"v {x * self.scale:.6f} {y * self.scale:.6f} {z * self.scale:.6f}")
        if normals is None:
            indices = [str(self.vertices + i + 1) for i in range(len(points))]
        else:
            self.lines.extend(f"vn {x:.6f} {y:.6f} {z / self.depth_scale:.6f}" for x, y, z in normals)
            indices = [f"{self.vertices + i + 1}//{self.normals + i + 1}" for i in range(len(points))]
            self.normals += len(normals)
        self.lines.append("f " + " ".join(indices))
        self.vertices += len(points)

    def box(self, x0, y0, z0, x1, y1, z1, color):
        points = ((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1),
                  (x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1))
        for ids in ((0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1),
                    (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)):
            self.face(tuple(points[i] for i in ids), color)

    def lathe(self, profile, point, sides=28, reverse=False, closed=False):
        rings = [tuple(point(at, radius * cos(tau * i / sides), radius * sin(tau * i / sides))
                       for i in range(sides)) for at, radius, _ in profile]
        def face(points, color):
            self.face(points[::-1] if reverse else points, color)

        for section, (_, _, color) in enumerate(profile[:-1]):
            a, b = rings[section:section + 2]
            for i in range(sides):
                j = (i + 1) % sides
                face((a[i], a[j], b[j], b[i]), color)
        if not closed:
            face(rings[0][::-1], profile[0][2])
            face(rings[-1], profile[-1][2])

    def shell(self, faces, color):
        """Write the faces of a convex piece with outward winding."""
        points = [point for points in faces for point in points]
        center = tuple(sum(axis) / len(axis) for axis in zip(*points))
        for face in faces:
            a, b, c = face[:3]
            u, v = ([p - q for p, q in zip(point, a)] for point in (b, c))
            normal = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
            exterior = sum(n * (p - q) for n, p, q in zip(normal, a, center))
            self.face(face if exterior >= 0 else face[::-1], color)

    def loft(self, first, last, color):
        sides = [(a, first[i - 1], last[i - 1], last[i]) for i, a in enumerate(first)]
        self.shell([first, last, *sides], color)


def small_bomb(length, radius):
    mesh = Mesh()
    olive, band = "596040", "bc9d49"
    profile = [(-.5, .06, "485044"), (-.47, .31, olive), (-.42, .55, olive),
               (-.36, .78, olive), (-.30, .90, olive),
               (-.265, .95, olive), (-.054, 1, band),
               (-.03, 1, olive), (.19, .99, band), (.23, .97, olive),
               (.32, .78, olive), (.42, .46, olive), (.55, .27, "485044")]
    mesh.lathe(profile, lambda a, x, y: (x * radius, y * radius + radius, a * length))
    for quadrant in range(4):
        angle = tau * quadrant / 4 + tau / 8
        def fin(distance, side, z):
            return (radius * (distance * cos(angle) - side * sin(angle)),
                    radius * (1 + distance * sin(angle) + side * cos(angle)), z * length)
        template = ((.55, .34), (1.36, .45), (1.36, .61), (.28, .55))
        for side in (-.035, .035):
            face = tuple(fin(d, side, z) for d, z in template)
            mesh.face(tuple(reversed(face)) if side < 0 else face, "596548")
        corner = 0.92 * radius
        if quadrant % 2 == 0:
            x = corner if quadrant == 0 else -corner
            mesh.box(x - .013, radius - corner, .51 * length, x + .013, radius + corner, .61 * length, "50593e")
        else:
            y = radius + (corner if quadrant == 1 else -corner)
            mesh.box(-corner, y - .013, .51 * length, corner, y + .013, .61 * length, "50593e")
    return mesh


def mark82_model():
    mesh = Mesh(scale=1.3)
    length, radius = 1.72, .165
    olive, tail, band = "50573d", "454c39", "c1a04c"
    profile = [(-.5, .055, "3f4137"), (-.477, .23, olive), (-.444, .44, olive),
               (-.397, .64, olive), (-.354, .78, band), (-.330, .84, olive),
               (-.270, .93, olive), (-.190, .98, olive), (-.110, 1, olive),
               (.015, 1, olive), (.135, .92, tail), (.245, .72, tail),
               (.370, .43, tail), (.460, .33, tail), (.5, .31, tail)]
    mesh.lathe(profile, lambda a, x, y: (x * radius, y * radius + radius, a * length), 36)

    # Swept fins on the tapered rear, using game-art proportions.
    outline = ((.70, .202), (1.40, .338), (1.40, .485), (.30, .5))
    for quadrant in range(4):
        angle = tau * quadrant / 4 + tau / 8
        panels = []
        for side in (-.006, .006):
            panels.append([(radius * distance * cos(angle) - side * sin(angle),
                            radius * (1 + distance * sin(angle)) + side * cos(angle), z * length)
                           for distance, z in outline])
        mesh.face(panels[0][::-1], tail)
        mesh.face(panels[1], "596047")
        for i in range(len(outline)):
            j = (i + 1) % len(outline)
            mesh.face((panels[0][i], panels[0][j], panels[1][j], panels[1][i]), tail)

    # Visible eye for the Dirt Town tow chain.
    mesh.box(-.051, .324, -.025, -.032, .408, .025, tail)
    mesh.box(.032, .324, -.025, .051, .408, .025, tail)
    mesh.box(-.051, .392, -.025, .051, .411, .025, "687057")
    return mesh


def box(digital=False):
    mesh = Mesh()
    mesh.box(-.29, .01, -.23, .29, .22, .23, "3f544b" if digital else "44433c")
    mesh.box(-.3, .22, -.235, .3, .265, .235, "728277" if digital else "8a887e")
    if digital:
        mesh.box(-.245, .265, -.15, .245, .283, .15, "263339")
        mesh.box(-.212, .283, -.12, .065, .290, .035, "416a70")
        for column in range(3):
            x = .103 + column * .047
            mesh.box(x, .283, -.105, x + .03, .293, -.064, "a5a693")
        mesh.box(.115, .283, -.007, .24, .295, .063, "bb703e")
    for column in range(6):
        x = (column - 2.5) * .079
        mesh.box(x - .016, .24, -.252, x + .016, .264, -.213, "b79a56")
    for x in (-.225, .19):
        mesh.box(x, .04, -.246, x + .03, .22, -.22, "ad9a73")
    if not digital:
        mesh.box(-.085, .265, -.017, .085, .292, .097, "373b38")
        mesh.box(-.024, .292, .015, .024, .52, .065, "7e817b")
        mesh.box(-.19, .50, -.005, .19, .555, .085, "865e37")
        for x in (-.19, .151):
            mesh.box(x, .502, -.007, x + .039, .555, .087, "594532")
    return mesh


def spool():
    mesh = Mesh()
    profile = [(0, .20, "987c4d"), (.03, .20, "b29665"), (.032, .14, "465044"),
               (.18, .14, "b29665"), (.182, .20, "987c4d"), (.215, .20, "b29665"),
               (.218, .065, "684d32"), (.235, .065, "684d32")]
    mesh.lathe(profile, lambda height, x, z: (x, height, -z), 24)
    return mesh


def supply_crate(large):
    mesh = Mesh()
    width, height, length = (0.64, 0.91, 1.33) if large else (0.43, 0.59, 0.70)
    wood, frame = ("676647", "494b36") if large else ("77714a", "515239")
    mesh.box(-width, .11, -length, width, height, length, wood)
    for x in (-width + .14, width - .14):
        mesh.box(x - .085, 0, -length, x + .085, .14, length, frame)
        mesh.box(x - .065, height, -length, x + .065, height + .065, length, frame)
    for sign in (-1, 1):
        x0, x1 = sorted((sign * width, sign * (width + .045)))
        for z in (-.75 * length, .75 * length):
            mesh.box(x0, .13, z - .065, x1, height, z + .065, frame)
        z0, z1 = sorted((sign * length, sign * (length + .035)))
        mesh.box(-.12, .50 * height, z0, .12, .68 * height, z1, "b6a374")
    return mesh


TRUCK_AXLES = (("f", 2.65), ("m", -1.10), ("r", -2.64))
TRUCK_HUB_HEIGHT = .31
TRUCK_HALF_TRACK = 1.15
TRUCK_TIRE_SCALE = .70 / .52
TRUCK_CAB_REAR = .76
TRUCK_CAB_DEPTH_SCALE = .80


def truck_prop_shaft(mesh, label, start, end, start_parent, end_parent):
    steel, dark, collar = "69736a", "39453e", "515c52"
    sy, sz = start[1:]
    ey, ez = end[1:]
    length = hypot(ey - sy, ez - sz)
    def at_low(at, u, v):
        return (u, sy + v, sz + at)

    def at_high(at, u, v):
        return (u, ey + v, ez + at)

    mesh.part(f"stub_{label}_low", start, start_parent)
    mesh.lathe([(-.066, .079, collar), (-.046, .091, dark), (.021, .090, steel),
                (.043, .065, collar)], at_low, 16)
    mesh.box(-.100, sy - .025, sz - .012, .100, sy + .025, sz + .044, steel)
    # The native solver aims each part's local +Z at the opposite joint.
    # Author both pieces straight along +Z, including the sleeve at the high end.
    mesh.part(f"prop_{label}_tube", start, start_parent)
    mesh.lathe([(0, .055, steel), (.061, .057, dark), (.137, .050, collar), (.178, .069, steel),
                (.206, .069, dark), (length * .66 - .038, .067, steel),
                (length * .66, .069, collar)], at_low, 18)
    def balance_plate(at):
        return [at_low(at, u, v) for u, v in ((-.022, -.067), (.022, -.067), (.022, -.077), (-.022, -.077))]
    mesh.loft(balance_plate(length * .31), balance_plate(length * .43), "8a8a73")
    mesh.part(f"stub_{label}_high", end, end_parent)
    mesh.lathe([(-.036, .066, steel), (-.019, .087, dark),
                (.035, .087, collar), (.061, .076, steel)], at_high, 16)
    mesh.box(-.023, ey - .102, ez - .043, .023, ey + .102, ez + .009, steel)
    mesh.part(f"prop_{label}_slip", end, end_parent)
    mesh.lathe([(0, .050, collar), (.065, .065, steel), (.114, .064, dark),
                (.149, .045, collar), (length * .54, .043, steel)], at_high, 18)


def truck_leaf_pack(mesh, x, z, seat, half_length, lift, layers):
    for layer in range(layers):
        reach = half_length - layer * .049
        height = seat - layer * .012
        color = "596257" if layer % 2 else "494f44"
        def section(t):
            y = height + lift * t * t
            zz = z + reach * t
            return [(x - .063, y, zz), (x + .063, y, zz),
                    (x + .063, y + .011, zz), (x - .063, y + .011, zz)]
        for step in range(10):
            mesh.loft(section(step / 5 - 1), section((step + 1) / 5 - 1), color)


def truck_bushing(mesh, x, y, z, radius=.057, width=.158):
    mesh.lathe([(x - width / 2, radius * .74, "79816e"), (x - width / 2 + .019, radius, "424d43"),
                (x + width / 2 - .019, radius, "79816e"), (x + width / 2, radius * .74, "667063")],
               lambda a, u, v: (a, y + u, z + v), 12)


def truck_recovery_eye(mesh, x, y, z, outward):
    color = "888e79"
    mount_z = z - outward * .164
    lo, hi = sorted((mount_z - outward * .055, z - outward * .055))
    mesh.box(x - .079, y - .062, lo, x + .079, y + .062, hi, "535d4d")
    lo, hi = sorted((mount_z - outward * .032, mount_z + outward * .029))
    mesh.box(x - .128, y - .082, lo, x + .128, y + .082, hi, "686f5b")
    for offset in (-.097, .097):
        mesh.lathe([(outward * mount_z + .028, .023, color), (outward * mount_z + .042, .019, "707664")],
                   lambda along, u, v: (x + offset + u * outward, y + v, outward * along), 8)

    def section(angle):
        ca, sa = cos(angle), sin(angle)
        return [(x + ca * a, y + h, z + sa * b) for a, h, b in
                ((.054, -.013, .049), (.105, -.016, .099), (.106, .012, .100),
                 (.096, .025, .089), (.054, .020, .049))]
    for i in range(24):
        mesh.loft(section(tau * i / 24), section(tau * (i + 1) / 24), color)


def hoist_slide_nodes(mesh, name, origin, parent, vertical=False, arm=3):
    # Equal and opposite rotations cancel the arc and translate the tip in a straight line.
    x, y, z = origin
    midpoint = (x, y, z - arm) if vertical else (x, y - arm, z)
    mesh.node(f"{name}_a", origin, parent)
    mesh.node(f"{name}_b", midpoint, f"{name}_a")
    mesh.node(f"{name}_c", origin, f"{name}_b")
    return f"{name}_c"


def truck_hoist(mesh):
    origin = (0, 2.48, -1.52)
    steel, shadow, ochre = "838b78", "424c42", "ba9852"
    # The fixed rail bolts under the roof of the container.
    mesh.box(-.185, 2.534, -2.86, .185, 2.607, .455, shadow)
    for z in (-2.69, -1.69, -.69, .31):
        mesh.box(-.235, 2.575, z - .044, .235, 2.639, z + .044, steel)
    boom = hoist_slide_nodes(mesh, "hoist_boom", origin, "body")
    mesh.part("hoist_outer_rail", origin, boom)
    mesh.box(-.132, 2.510, -2.85, .132, 2.558, .39, steel)
    mesh.box(-.101, 2.478, -2.85, .101, 2.510, -2.69, ochre)
    inner = hoist_slide_nodes(mesh, "hoist_inner", origin, boom)
    mesh.part("hoist_trolley", origin, inner)
    mesh.box(-.072, 2.485, -1.72, .072, 2.536, .54, shadow)
    mesh.box(-.146, 2.452, -1.67, .146, 2.503, -1.37, steel)
    mesh.lathe([(-.111, .066, ochre), (-.091, .066, shadow),
                (.091, .066, ochre), (.111, .066, steel)],
               lambda x, u, v: (x, 2.49 + u, -1.52 + v), 14)
    for index in range(37):
        rope = hoist_slide_nodes(mesh, f"hoist_rope_{index}", origin, inner, vertical=True, arm=6)
        mesh.part(f"hoist_line_{index}", origin, rope)
        r = .0105 - index * .00005
        mesh.lathe([(2.18, r, "a79975"), (2.48, r, shadow)],
                   lambda y, u, v: (v, y, -1.52 + u), 8)
    hook = hoist_slide_nodes(mesh, "hoist_hook", origin, inner, vertical=True, arm=6)
    mesh.part("hoist_hook_mesh", origin, hook)
    mesh.box(-.023, 2.405, -1.543, .023, 2.48, -1.497, steel)
    mesh.box(-.059, 2.391, -1.558, .013, 2.417, -1.489, ochre)
    mesh.box(-.061, 2.415, -1.553, -.034, 2.451, -1.491, ochre)
    mesh.part("body")


def truck_auger(mesh):
    pivot = (0, 3.49, -3.50)
    steel, frame, dark, worn = "778176", "535b47", "353e38", "ae954d"
    _, py, pz = pivot

    def axial_box(x0, y0, z0, x1, y1, z1, color):
        mesh.box(x0, py + y0, pz + z0, x1, py + y1, pz + z1, color)

    def hinge_bearing(x0, x1, color):
        for i in range(20):
            a, b = tau * i / 20, tau * (i + 1) / 20
            def section(angle):
                return [(x, py + radius * cos(angle), pz + radius * sin(angle))
                        for x, radius in ((x0, .056), (x1, .056), (x1, .104), (x0, .104))]
            mesh.loft(section(a), section(b), color)

    # The roof trays telescope through hollow channels. Keep the carrier at
    # the aft end of the inner tray so the hinge swings outside the rail ends.
    def roof_channel(x, half, z0, z1, color):
        y, wall = 2.83, .014
        mesh.box(x - half, y - half, z0, x + half, y - half + wall, z1, color)
        mesh.box(x - half, y + half - wall, z0, x + half, y + half, z1, color)
        mesh.box(x - half, y - half + wall, z0, x - half + wall, y + half - wall, z1, color)
        mesh.box(x + half - wall, y - half + wall, z0, x + half, y + half - wall, z1, color)

    for x in (-.37, .37):
        roof_channel(x, .117, -3.06, .39, dark)
        for z in (-2.76, -1.23, .28):
            mesh.box(x - .133, 2.649, z - .10, x + .133, 2.713, z + .10, frame)
    boom = hoist_slide_nodes(mesh, "auger_boom", pivot, "body")
    mesh.part("auger_outer_rail", pivot, boom)
    for x in (-.37, .37):
        roof_channel(x, .087, -3.14, .32, steel)
    carriage = hoist_slide_nodes(mesh, "auger_inner", pivot, boom)
    mesh.part("auger_carriage", pivot, carriage)
    for x in (-.37, .37):
        mesh.box(x - .052, 2.778, -3.29, x + .052, 2.882, .24, frame)
    axial_box(-.89, -.672, .21, .89, -.42, .335, dark)
    for side in (-1, 1):
        x0, x1 = sorted((side * .766, side * .885))
        axial_box(x0, -.42, -.085, x1, -.079, .335, frame)
        hinge_bearing(x0, x1, steel)
    mesh.lathe([(-.90, .049, worn), (.90, .049, steel)],
               lambda x, y, z: (x, py + y, pz + z), 16)

    mesh.hinge("auger_fold", pivot, (.13, 0, 0))
    mesh.parents["auger_fold"] = carriage
    # The fixed mast is tied to the hinge. Each smaller C rail slides inside
    # the previous rail, with the open sides facing the motor's crosshead.
    # The crosshead's web passes through the slots throughout the full stroke.
    axial_box(-.742, -.10, .065, .742, .10, .15, frame)
    for side in (-1, 1):
        x0, x1 = sorted((side * .57, side * .752))
        hinge_bearing(x0, x1, frame)

    def mast_channel(half, color, start=.15, end=1.71):
        wall = .011
        for x in (-.62, .62):
            x0, x1 = x - half, x + half
            out0, out1 = (x1 - wall, x1) if x > 0 else (x0, x0 + wall)
            axial_box(x0, -half, start, x1, -half + wall, end, color)
            axial_box(x0, half - wall, start, x1, half, end, color)
            axial_box(out0, -half + wall, start, out1, half - wall, end, color)

    mast_channel(.122, dark)
    stage = "auger_fold"
    for index, width in enumerate((.098, .074, .050, .025), start=1):
        name = f"auger_guide_{index}"
        stage = hoist_slide_nodes(mesh, name, pivot, stage)
        mesh.part(f"{name}_sleeve", pivot, stage)
        if index < 4:
            mast_channel(width, steel if index % 2 else frame, .17, 1.73)
        else:
            for x in (-.62, .62):
                axial_box(x - width, -width, .17, x + width, width, 1.73, steel)

    mesh.part("auger_drive_head", pivot, stage)
    for side in (-1, 1):
        x0, x1 = sorted((side * .216, side * .595))
        axial_box(x0, -.027, .33, x1, .027, .43, worn)
    axial_box(-.216, -.17, .28, .216, .17, .70, frame)
    mesh.lathe([(.70, .137, dark), (.76, .137, steel), (.80, .096, worn)],
               lambda along, x, y: (x, py + y, pz + along), 16)

    spin_pivot = (0, py, pz + .80)
    mesh.part("auger_spin", spin_pivot, "auger_drive_head")
    mesh.markers["auger_spin_axis"] = ("auger_spin", (0, 0, .13))
    mesh.lathe([(.80, .083, steel), (2.40, .083, dark), (2.525, .073, worn),
                (2.60, .016, worn)], lambda along, x, y: (x, py + y, pz + along), 16)
    for start in (0, pi):
        def flight(i, radius, lip=0):
            angle = start + tau * i / 16
            reach = radius * min(1, (i + 9) / 15, (55 - i) / 12)
            return (reach * cos(angle), py + reach * sin(angle), pz + .83 + i * .030 + lip)

        for i in range(53):
            a, b = flight(i, .084), flight(i + 1, .084)
            c, d = flight(i, .41), flight(i + 1, .41)
            e, f = flight(i, .41, .018), flight(i + 1, .41, .018)
            mesh.face((a, c, d, b), steel)
            mesh.face((b, f, e, a), frame)
            mesh.face((c, e, f, d), worn if i >= 49 else dark)
    mesh.part("body")


def truck_front_spring(mesh, tag, x, hanger, axle):
    _, base_y, base_z = hanger
    _, axle_y, axle_z = axle
    length = hypot(axle_y - base_y, axle_z - base_z)
    mesh.part(f"leaf_{tag}", hanger, "body")
    # Half a spring per hanger. The native pinned link aims its +Z axis at the saddle.
    for layer in range(7):
        rise = .046 - layer * .017
        first, last = layer * .040, length + .117 - layer * .004
        def section(t):
            z = base_z + first + (last - first) * t
            y = base_y + rise - .047 * sin(pi * t)
            return [(x - .063, y, z), (x + .063, y, z),
                    (x + .063, y + .013, z), (x - .063, y + .013, z)]
        for i in range(8):
            color = "586255" if layer % 2 else "414b40"
            mesh.loft(section(i / 8), section((i + 1) / 8), color)
    mesh.part(f"leaf_seat_{tag}", axle, "axle_f")
    mesh.box(x - .092, axle_y - .091, axle_z - .134, x + .092, axle_y + .068, axle_z + .134, "515d50")


def truck_wheel(mesh, side, z):
    def wheel_point(x, y, depth):
        return (side * TRUCK_HALF_TRACK + x * TRUCK_TIRE_SCALE,
                TRUCK_HUB_HEIGHT + y * TRUCK_TIRE_SCALE, z + depth * TRUCK_TIRE_SCALE)

    tire = "282b26"
    sidewall = "373b32"
    hub = "515740"
    profile = [(-.190, .285, hub), (-.188, .351, sidewall), (-.178, .431, tire),
               (-.155, .475, tire), (-.111, .494, tire), (.111, .494, tire),
               (.155, .475, tire), (.178, .431, sidewall), (.188, .351, hub),
               (.194, .293, "777e5c"), (.169, .276, "5c664b"), (.086, .229, "424c38"),
               (.092, .138, hub), (.193, .118, "636a4c"), (.210, .084, "767b59")]
    if side < 0:
        profile = [(-a, r, profile[max(i - 1, 0)][2]) for i, (a, r, _) in reversed(list(enumerate(profile)))]
    mesh.lathe(profile, wheel_point, 48)
    for k in range(32):
        turn = tau * k / 32
        for edge in (-1, 1):
            # Alternate the two tread rows to make rotation readable at a glance.
            outline = [(edge * a, turn + edge * t) for a, t in
                       ((.012, -.010), (.141, .048), (.154, .140), (.028, .093))]
            def tread(radius):
                return [wheel_point(x, radius * cos(a), radius * sin(a)) for x, a in outline]
            mesh.loft(tread(.463), tread(.520 if k % 4 else .518), "3b3c31" if k % 3 == 0 else "31342b")
    for i in range(10):
        angle = tau * i / 10
        cy, cz = .186 * cos(angle), .186 * sin(angle)
        profile = [(side * .094, .019, "3f4535"), (side * .120, .019, "6b7256"),
                   (side * .128, .013, "777d62")]
        profile.sort()
        mesh.lathe(profile, lambda a, u, v: wheel_point(a, cy + u, cz + v), 6)


def ammo_truck():
    mesh = Mesh()
    olive, worn, shaded = "626b4f", "737c5d", "4e5842"
    frame, steel, seam, glass = "303a30", "6b7562", "394333", "455d61"

    def strip(a, b, width, depth, color):
        # Thin diagonal details in the side plane, with real thickness.
        dx, dy, dz = (b[i] - a[i] for i in range(3))
        length = (dy * dy + dz * dz) ** .5
        wing = (0, -dz * width / length, dy * width / length) if length else (0, width, 0)
        def edge(x):
            return [(p[0] + x, p[1] + side * wing[1], p[2] + side * wing[2])
                    for p, side in ((a, -1), (b, -1), (b, 1), (a, 1))]
        mesh.loft(edge(-depth), edge(depth), color)

    # Soft shoulders on the tilt hood sit above the stamped fender aprons.
    def hood_section(z, width, roof):
        return [(-width, 1.425, z), (width, 1.425, z), (width, roof - .215, z),
                (.97 * width, roof - .139, z), (.86 * width, roof - .065, z),
                (.64 * width, roof - .017, z), (0, roof, z), (-.64 * width, roof - .017, z),
                (-.86 * width, roof - .065, z), (-.97 * width, roof - .139, z),
                (-width, roof - .215, z)]
    hood = [hood_section(3.405 - (3.405 - z) * 1.245, width, y) for z, width, y in
            ((2.19, .875, 2.139), (2.26, .873, 2.175), (2.48, .848, 2.182),
             (3.03, .815, 2.128), (3.25, .784, 2.049), (3.405, .759, 1.941))]
    # Average the section tangents across the hood's rolled shoulder.
    def hood_normal(section, vertex):
        ring = hood[section]
        b = ring[(vertex + 1) % len(ring)]
        previous = ring[vertex - 1]
        u = [b[i] - previous[i] for i in range(3)]
        z0 = hood[max(0, section - 1)][vertex]
        z1 = hood[min(len(hood) - 1, section + 1)][vertex]
        v = [z1[i] - z0[i] for i in range(3)]
        return (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    for section in range(len(hood) - 1):
        for vertex in range(len(hood[section])):
            following = (vertex + 1) % len(hood[section])
            corners = ((section, vertex), (section, following), (section + 1, following), (section + 1, vertex))
            mesh.face([hood[a][b] for a, b in corners], olive, [hood_normal(a, b) for a, b in corners])
    mesh.face(hood[0][::-1], shaded)
    mesh.face(hood[-1], shaded)
    # Flush mesh grille with outer uprights and integral blackout-light pockets.
    mesh.box(-.803, 1.316, 3.356, .803, 1.826, 3.448, shaded)
    mesh.box(-.546, 1.360, 3.447, .546, 1.806, 3.463, seam)
    mesh.box(-.506, 1.392, 3.463, .506, 1.772, 3.478, "263024")
    for i in range(17):
        x = -.474 + i * .059
        mesh.box(x, 1.391, 3.477, x + .014, 1.773, 3.492, shaded)
    for i in range(6):
        y = 1.40 + i * .066
        mesh.box(-.510, y, 3.486, .51, y + .017, 3.507, shaded)
    for y in (1.410, 1.754):
        mesh.box(-.512, y, 3.506, .512, y + .023, 3.519, olive)
    mesh.box(-.084, 1.552, 3.511, .084, 1.630, 3.529, "677150")
    mesh.box(-1.098, .904, 3.434, 1.098, 1.100, 3.591, shaded)
    mesh.box(-.926, 1.096, 3.416, .926, 1.122, 3.586, worn)
    # The winch drum sits in a center cradle behind an open roller fairlead.
    mesh.box(-.303, .966, 3.120, .303, 1.092, 3.542, frame)
    mesh.box(-.273, 1.105, 3.202, .273, 1.155, 3.542, shaded)
    mesh.box(-.273, .899, 3.539, .273, .953, 3.640, steel)
    mesh.box(-.273, 1.126, 3.539, .273, 1.180, 3.640, steel)
    mesh.lathe([(-.237, .103, frame), (-.196, .103, steel), (-.171, .087, "4a5049"),
                (.171, .087, steel), (.196, .103, frame), (.237, .103, shaded)],
               lambda a, u, v: (a, 1.102 + u, 3.236 + v), 20)
    for y in (.979, 1.101):
        mesh.lathe([(-.229, .031, frame), (-.207, .036, steel),
                    (.207, .036, steel), (.229, .031, frame)],
                   lambda a, u, v: (a, y + u, 3.621 + v), 16)
    for x in (-.220, .220):
        mesh.lathe([(.929, .028, frame), (.962, .037, steel), (1.116, .037, frame),
                    (1.154, .028, steel)], lambda y, u, v: (x + v, y, 3.620 + u), 14)
    mesh.box(.345, .919, 3.569, .471, 1.119, 3.619, shaded)
    mesh.box(.371, .947, 3.616, .450, 1.070, 3.643, frame)
    for x in (-.62, .62):
        truck_recovery_eye(mesh, x, 1.035, 3.750, 1)
    for side in (-1, 1):
        def stock(a, b, y0, z0, y1, z1, color):
            lo, hi = sorted((side * a, side * b))
            mesh.box(lo, y0, z0, hi, y1, z1, color)
        stock(.51, .72, .67, -3.41, 1.10, 3.40, frame)
        stock(.56, .73, .78, -3.39, .83, 3.40, steel)
        # Pressed bed supports and running gear occupy the gap above the rails.
        stock(.725, .815, .785, -3.37, 1.180, .707, shaded)
        stock(.800, .856, 1.117, -3.36, 1.181, .696, olive)
        for z in (-3.211, -2.620, -2.012, -1.408, -.810, -.219, .391):
            stock(.835, .878, .821, z - .036, 1.159, z + .036, steel)
            stock(.819, .885, .847, z + .061, .880, z + .091, frame)
        stock(.72, .91, .769, 1.782, 1.392, 2.205, shaded)
        stock(.743, 1.055, .943, -2.513, 1.140, -1.303, frame)
        stock(.863, .988, 1.005, -2.461, 1.145, -1.372, olive)
        stock(.872, .999, .890, -.384, 1.383, .729, frame)
        stock(.81, .94, .89, 3.53, 1.16, 3.61, shaded)
        stock(.84, .91, .95, 3.61, 1.095, 3.634, steel)

        # Top of the fender wraps around the swept path of the front tire.
        def arch(x, radius, t):
            return (x * side, TRUCK_HUB_HEIGHT + radius * sin(t), TRUCK_AXLES[0][1] + radius * cos(t))
        angles = [(.16 + .68 * k / 13) * pi for k in range(14)]
        for t0, t1 in zip(angles, angles[1:]):
            def arc(x, depth):
                return [arch(x, depth, t0), arch(x, depth, t1),
                        arch(x, depth + .079, t1), arch(x, depth + .079, t0)]
            mesh.loft(arc(.65, .837), arc(1.29, .825), olive)
            mesh.loft(arc(1.29, .825), arc(1.437, .805), shaded)
        def apron(z, outer, low, high):
            return [(side * x, y, z) for x, y in
                    ((.64, low), (outer, low), (outer, low + .073), (.883, low + .098),
                     (.876, high - .055), (.821, high), (.64, high))]
        sections = ((1.852, 1.115, .927, 1.816), (2.343, 1.206, 1.164, 1.836),
                    (2.954, 1.206, 1.181, 1.789), (3.265, 1.173, .964, 1.748),
                    (3.388, 1.070, 1.135, 1.723))
        for a, b in zip(sections, sections[1:]):
            mesh.loft(apron(*a), apron(*b), olive)
        for z in (2.173, 2.398, 2.600, 2.802, 3.004, 3.196):
            strip((side * .887, 1.392, z - .076), (side * .886, 1.612, z + .003), .012, .012, shaded)
        x = side * .662
        mesh.lathe([(3.444, .129, seam), (3.488, .129, steel),
                    (3.516, .107, "c3c7b1"), (3.537, .078, "d3d6bf")],
                   lambda z, u, v: (x + u, 1.500 + v, z), 24)
        stock(.566, .778, 1.688, 3.447, 1.780, 3.473, seam)
        stock(.598, .751, 1.706, 3.473, 1.753, 3.481, "766f4c")
        stock(.826, 1.166, 1.155, 3.215, 1.308, 3.402, olive)
        marker_x = side * .983
        mesh.lathe([(3.401, .082, shaded), (3.425, .079, "b27d45"), (3.438, .060, "dc9b51")],
                   lambda z, u, v: (marker_x + u, 1.247 + v, z), 20)

        # Door stamping, driver step, mirror and tank.
        mesh.depth_origin = TRUCK_CAB_REAR
        mesh.depth_scale = TRUCK_CAB_DEPTH_SCALE
        stock(.65, 1.07, 1.105, .76, 2.040, 2.26, olive)
        stock(1.066, 1.084, 1.242, .934, 2.044, 2.145, seam)
        stock(1.082, 1.106, 1.267, .961, 2.031, 2.124, olive)
        stock(1.104, 1.114, 1.286, 1.004, 1.309, 2.105, shaded)
        stock(1.104, 1.121, 1.897, 1.041, 1.954, 1.182, seam)
        stock(1.117, 1.139, 1.915, 1.068, 1.938, 1.171, steel)
        for height in (1.42, 1.88):
            stock(1.101, 1.132, height, 2.074, height + .051, 2.164, shaded)
        stock(.71, 1.169, .792, 1.033, .857, 1.975, frame)
        stock(.78, 1.196, .965, 1.069, 1.026, 1.935, steel)
        for i in range(8):
            z = 1.14 + .095 * i
            stock(.99, 1.201, 1.026, z, 1.037, z + .020, seam)
        strip((1.088 * side, 1.680, 2.150), (1.337 * side, 2.153, 2.263), .015, .015, shaded)
        strip((1.087 * side, 1.831, 2.184), (1.337 * side, 2.454, 2.263), .015, .015, shaded)
        stock(1.313, 1.370, 2.149, 2.241, 2.495, 2.287, shaded)
        stock(1.366, 1.507, 2.176, 2.241, 2.475, 2.285, frame)
        stock(1.385, 1.491, 2.195, 2.231, 2.455, 2.243, "859899")
        mesh.depth_scale = 1.0
        mesh.depth_origin = 0.0
        # The strapped fuel tank fills the space beneath the forward end of the bed.
        stock(.578, 1.013, .697, -.172, 1.188, .616, shaded)
        stock(.597, 1.029, .734, -.129, 1.208, .566, olive)
        for z in (-.041, .466):
            stock(.557, 1.053, .812, z - .032, .872, z + .038, steel)
            stock(1.023, 1.051, .719, z - .025, 1.202, z + .025, steel)
            stock(.601, 1.051, 1.195, z - .025, 1.223, z + .025, steel)
        # Flaps hang below an outboard bar. The inboard leg meets the frame
        # and a diagonal brace runs forward to the bed or the cab step.
        for z, top, bottom, brace_z in ((1.753, .871, .328, 1.411),
                                        (-3.464, .934, .281, -3.112)):
            stock(.566, .757, top - .030, brace_z - .077, top + .107, brace_z + .081, frame)
            stock(.792, 1.416, top - .021, z - .029, top + .038, z + .048, shaded)
            strip((side * .725, top + .043, brace_z), (side * .821, top + .011, z), .032, .043, steel)
            strip((side * 1.291, top + .003, z), (side * 1.087, top + .181, brace_z), .023, .022, shaded)
            stock(1.036, 1.152, top + .147, brace_z - .046, top + .212, brace_z + .046, frame)

            def flap_plane(depth):
                return [(side * x, y, z + depth + (top - y) * -.044)
                        for x, y in ((.832, top), (.839, bottom + .048), (.899, bottom),
                                     (1.323, bottom), (1.385, bottom + .047), (1.389, top))]
            mesh.loft(flap_plane(-.034), flap_plane(-.013), "333830")
            stock(.834, 1.390, top - .067, z - .045, top - .021, z - .027, steel)
            for x in (.899, 1.057, 1.215, 1.354):
                mesh.lathe([(z - .057, .018, "818471"), (z - .043, .023, steel)],
                           lambda zz, u, v: (side * x + u, top - .042 + v, zz), 8)
            for x in (.915, 1.042, 1.170, 1.294):
                strip((side * x, top - .115, z - .040), (side * x, bottom + .066, z - .055),
                      .007, .015, "3d4338")

        # Rear bed skirts, cargo stakes, rub strips and latches.
        stock(.992, 1.148, 1.242, -3.30, 1.395, .66, shaded)
        stock(1.032, 1.075, 1.393, -3.265, 1.641, .626, olive)
        stock(1.052, 1.104, 1.601, -3.264, 1.663, .632, worn)
        for height, color in ((1.72, shaded), (1.885, olive), (2.045, worn)):
            stock(1.041, 1.088, height, -3.252, height + .105, .616, color)
        for z in (-3.247, -2.335, -1.425, -.505, .596):
            stock(1.076, 1.119, 1.38, z - .031, 2.182, z + .031, shaded)
            stock(1.099, 1.133, 1.718, z - .043, 1.765, z + .043, steel)
        stock(.72, 1.103, .881, -3.29, 1.237, -3.19, frame)
        stock(.76, 1.103, 1.004, -3.383, 1.196, -3.292, frame)
        stock(.864, 1.060, 1.058, -3.400, 1.133, -3.382, "a64737")
        stock(.793, .850, 1.058, -3.402, 1.132, -3.382, "dcaf63")

    mesh.depth_origin = TRUCK_CAB_REAR
    mesh.depth_scale = TRUCK_CAB_DEPTH_SCALE

    def cab_section(center_y, half_width, rear, front):
        return [(-half_width, center_y, rear + .066), (-half_width, center_y, front - .080),
                (-half_width + .11, center_y, front), (half_width - .11, center_y, front),
                (half_width, center_y, front - .080), (half_width, center_y, rear + .066),
                (half_width - .098, center_y, rear), (-half_width + .098, center_y, rear)]
    mesh.loft(cab_section(2.657, 1.119, .776, 2.243), cab_section(2.706, 1.119, .791, 2.231), worn)
    mesh.loft(cab_section(2.706, 1.105, .795, 2.226), cab_section(2.798, 1.047, .858, 2.168), shaded)
    mesh.loft(cab_section(2.798, 1.047, .858, 2.168), cab_section(2.823, .884, .952, 2.073), "666d53")
    mesh.box(-1.04, 1.743, .803, 1.04, 2.118, .86, shaded)
    mesh.box(-1.058, 1.978, 2.159, 1.058, 2.111, 2.288, olive)
    mesh.box(-1.083, 2.082, 2.252, 1.083, 2.143, 2.291, shaded)
    def mullion(x, lower, upper, low_z, high_z, width):
        def section(y, z):
            return [(x - width, y, z - .025), (x + width, y, z - .025),
                    (x + width, y, z + .020), (x - width, y, z + .020)]
        mesh.loft(section(lower, low_z), section(upper, high_z), olive)
    mullion(0, 2.107, 2.671, 2.282, 2.218, .027)
    mullion(0, 2.080, 2.674, .812, .842, .059)
    for side in (-1, 1):
        def pane(points, color, front):
            points = [(side * x, y, z) for x, y, z in points]
            mesh.face(points if (side > 0) == front else points[::-1], color)
        pane([(.024, 2.103, 2.285), (1.049, 2.103, 2.285), (1.034, 2.672, 2.220),
              (.024, 2.672, 2.220)], seam, True)
        pane([(.048, 2.146, 2.284), (1.006, 2.146, 2.284), (.991, 2.635, 2.228),
              (.048, 2.635, 2.228)], glass, True)
        pane([(.073, 2.588, 2.236), (.980, 2.588, 2.236), (.978, 2.622, 2.232),
              (.073, 2.622, 2.232)], "617b7a", True)
        for x, bottom, top, low_z, high_z in ((1.044, 2.100, 2.686, 2.281, 2.210),
                                              (1.016, 2.085, 2.679, .816, .844)):
            mullion(x * side, bottom, top, low_z, high_z, .041)
        strip((side * .173, 2.170, 2.309), (side * .492, 2.316, 2.294), .010, .012, seam)
        strip((side * .441, 2.297, 2.297), (side * .805, 2.370, 2.283), .015, .008, frame)
        pane([(.06, 2.084, .802), (.991, 2.084, .802), (.968, 2.660, .842),
              (.06, 2.660, .842)], seam, False)
        pane([(.133, 2.165, .806), (.915, 2.165, .806), (.885, 2.578, .834),
              (.133, 2.578, .834)], glass, False)
        # One-sided side glazing leaves the view clear from the cab.
        side_window = [(side * x, y, z) for x, y, z in
                       ((1.102, 2.013, .844), (1.102, 2.013, 2.244),
                        (1.070, 2.668, 2.173), (1.070, 2.668, .880))]
        mesh.face(side_window[::-1] if side > 0 else side_window, seam)
        pane_points = [(side * x, y, z) for x, y, z in
                       ((1.108, 2.060, .924), (1.108, 2.060, 2.181),
                        (1.077, 2.615, 2.122), (1.077, 2.615, .938))]
        mesh.face(pane_points[::-1] if side > 0 else pane_points, glass)
        strip((1.101 * side, 2.013, .857), (1.071 * side, 2.680, .887), .023, .014, olive)
        strip((1.103 * side, 2.016, 2.226), (1.074 * side, 2.680, 2.154), .025, .013, olive)
        strip((1.099 * side, 2.032, .894), (1.099 * side, 2.035, 2.206), .018, .015, worn)

    # Seats and low dash are visible from the driver's camera.
    mesh.box(-1.04, 1.39, .81, 1.04, 1.479, 2.27, frame)
    mesh.box(-1.021, 1.795, 1.955, 1.022, 2.102, 2.177, seam)
    for x in (-.69, -.10, .56):
        mesh.box(x - .258, 1.528, .928, x + .258, 1.692, 1.372, "646454")
        mesh.box(x - .261, 1.640, .911, x + .261, 2.059, 1.037, "5b5d4c")
    mesh.box(.199, 1.886, 1.944, .883, 2.086, 1.963, "4b5042")
    for x, radius in ((.272, .034), (.378, .034), (.522, .067), (.674, .040), (.786, .036)):
        mesh.lathe([(1.925, radius * .77, "272e26"), (1.933, radius, "8e8e76"),
                    (1.945, radius, seam)],
                   lambda z, u, v: (x + u, 1.994 + v, z), 16)
        mesh.box(x - .002, 1.997, 1.921, x + .003, 1.997 + radius * .55, 1.925, "dab880")
    # The cab terminal sits beside the gauges below the windshield.
    mesh.box(-.354, 1.968, 1.873, .112, 2.016, 2.142, frame)
    mesh.box(-.361, 2.006, 1.898, .118, 2.295, 2.134, seam)
    mesh.box(-.340, 2.027, 1.884, .095, 2.275, 1.905, steel)
    mesh.box(-.308, 2.077, 1.875, .064, 2.251, 1.890, "192e26")
    mesh.box(-.289, 2.123, 1.871, .046, 2.135, 1.878, "3a5f43")
    mesh.box(-.281, 2.206, 1.871, -.044, 2.218, 1.878, "71936e")
    for i, color in enumerate(("d0a15a", "54a8a8", "946f9b", "78a174", "5c80b4", "cac6aa")):
        x = -.292 + .058 * i
        mesh.box(x, 2.044, 1.877, x + .025, 2.058, 1.890, color)
    # The steering column and rim sit clear of the gauges and windshield.
    mesh.box(.532, 1.882, 1.768, .604, 1.971, 1.968, frame)
    wheel_center = (.566, 2.023, 1.746)
    for i in range(32):
        def rim(angle):
            x, y, z = wheel_center
            return [(x + (.20 + .015 * cos(t)) * cos(angle),
                     y + .876 * (.20 + .015 * cos(t)) * sin(angle) + .48 * .015 * sin(t),
                     z + .48 * (.20 + .015 * cos(t)) * sin(angle) - .876 * .015 * sin(t))
                    for t in (k * tau / 8 for k in range(8))]
        mesh.loft(rim(i * tau / 32), rim((i + 1) * tau / 32), "2d332d")
    x, y, z = wheel_center
    mesh.box(x - .166, y - .017, z - .028, x + .166, y + .019, z + .016, frame)
    mesh.box(x - .050, y - .041, z - .049, x + .050, y + .041, z + .019, "485140")
    mesh.box(-.128, 1.485, 1.559, .128, 1.697, 1.894, seam)
    mesh.box(-.058, 1.680, 1.590, -.029, 1.821, 1.619, steel)
    mesh.box(-.091, 1.803, 1.551, -.007, 1.841, 1.635, frame)
    mesh.depth_scale = 1.0
    mesh.depth_origin = 0.0
    mesh.box(-1.11, 1.161, -3.30, 1.11, 1.331, .692, olive)
    for i in range(10):
        x = -1.066 + i * .215
        color = ("74715a", "756f55", "65644f", "817a62")[i % 4]
        mesh.box(x, 1.330, -3.273, x + .211, 1.380, .651, color)
    mesh.box(-1.084, 1.382, .651, 1.084, 1.715, .705, shaded)
    for height in (1.734, 1.899, 2.064):
        mesh.box(-1.084, height, .651, 1.084, height + .100, .702, olive)
    for z in (-2.98, -2.31, -1.61, -.93, -.26, .39):
        mesh.box(-.811, 1.085, z, .811, 1.213, z + .070, frame)
    mesh.box(-.216, .890, -3.447, .216, 1.070, -3.286, frame)
    mesh.box(-.096, .899, -3.498, .096, 1.024, -3.434, steel)
    mesh.box(-.93, .920, -3.452, .93, 1.076, -3.302, shaded)
    for x in (-.62, .62):
        truck_recovery_eye(mesh, x, .998, -3.603, -1)
    mesh.box(-.179, .24, -3.57, .179, .986, -3.385, frame)
    for x in (-.138, .138):
        mesh.box(x - .035, .28, -3.615, x + .035, .95, -3.562, steel)
    for y in (.34, .50, .66, .82):
        mesh.box(-.022, y - .016, -3.576, .022, y + .016, -3.564, "353d34")
    mesh.part("drop_hitch", (0, 0, 0))
    mesh.box(-.129, .72, -3.631, .129, .94, -3.543, shaded)
    mesh.box(-.146, .735, -3.816, .146, .767, -3.595, steel)
    mesh.box(-.146, .895, -3.816, .146, .925, -3.595, steel)
    mesh.lathe([(.735, .041, steel), (.919, .041, steel), (.932, .063, frame), (.946, .055, steel)],
               lambda y, x, z: (x, y, z - 3.71), 16, reverse=True)
    mesh.hinge("cargo_tailgate", (0, 1.388, -3.277), (.15, 0, 0))
    mesh.box(-1.084, 1.388, -3.277, 1.084, 1.715, -3.223, shaded)
    for height in (1.734, 1.899, 2.064):
        mesh.box(-1.084, height, -3.277, 1.084, height + .100, -3.226, olive)
    mesh.box(-.307, 1.489, -3.340, .307, 1.639, -3.275, "605f4c")
    for x in (-.761, .761):
        mesh.box(x - .05, 1.39, -3.336, x + .05, 1.72, -3.277, steel)
    for x in (-.48, .48):
        mesh.box(x - .041, 1.399, -3.223, x + .041, 2.167, -3.201, steel)
    mesh.part("body")

    # Fixed rear-access supply container, bolted to two skids on the cargo deck.
    box_color, box_recess = "697358", "535d47"
    for x in (-.674, .674):
        mesh.box(x - .103, 1.381, -2.952, x + .103, 1.493, .567, shaded)
        mesh.box(x - .079, 1.412, -3.181, x + .079, 1.477, -2.908, steel)
    mesh.box(-.896, 1.482, -2.926, .896, 1.519, .512, box_recess)
    mesh.box(-.896, 1.482, .457, .896, 2.597, .512, box_color)
    mesh.box(-.933, 2.562, -2.960, .933, 2.654, .544, shaded)
    mesh.box(-.855, 2.652, -2.879, .855, 2.686, .474, worn)
    for side in (-1, 1):
        wall0, wall1 = sorted((side * .839, side * .898))
        mesh.box(wall0, 1.488, -2.958, wall1, 2.595, .512, box_color)
        x0, x1 = sorted((side * .879, side * .928))
        mesh.box(x0, 1.491, -2.949, x1, 1.572, .544, shaded)
        for z in (-2.899, -2.473, -2.044, -1.615, -1.186, -.757, -.328, .101, .480):
            mesh.box(x0, 1.554, z - .036, x1, 2.576, z + .036, worn)
        for z in (-2.798, .432):
            mesh.box(x0, 1.527, z - .031, x1, 2.652, z + .032, frame)
    mesh.box(-.907, 1.477, -2.976, .907, 1.518, -2.922, box_recess)
    truck_hoist(mesh)
    truck_auger(mesh)
    for side, tag in ((-1, "r"), (1, "l")):
        x = .456 * side
        mesh.hinge(f"cargo_door_{tag}", (.872 * side, 1.546, -2.999), (0, .15, 0))
        mesh.box(x - .413, 1.519, -3.009, x + .413, 2.562, -2.974, box_color)
        mesh.box(x - .411, 1.528, -3.021, x + .411, 1.583, -3.005, shaded)
        mesh.box(x - .411, 2.491, -3.021, x + .411, 2.547, -3.005, worn)
        hinge_x = .761 * side
        for y in (1.648, 2.411):
            mesh.box(hinge_x - .067, y - .027, -3.039, hinge_x + .067, y + .027, -3.005, frame)
        x = .214 * side
        mesh.lathe([(1.586, .024, steel), (1.617, .024, frame), (2.454, .024, steel),
                    (2.481, .026, steel)], lambda y, u, v: (x + v, y, -3.042 + u), 10)
        mesh.box(x - .035, 1.942, -3.088, x + .035, 2.004, -3.028, frame)
        if side > 0:
            mesh.box(.312, 2.096, -3.031, .681, 2.231, -3.010, "9d9067")
            for i in range(3):
                mesh.box(.346, 2.119 + i * .035, -3.033, .655 - i * .034, 2.130 + i * .035, -3.031, box_recess)
    mesh.part("body")

    # Fixed cabinet on the driver's cargo wall, forward of the door hinges.
    for z in (-2.905, -2.615):
        mesh.box(1.045, 1.459, z - .030, 1.212, 1.991, z + .030, steel)
    mesh.box(1.096, 1.486, -2.96, 1.251, 2.025, -2.56, frame)
    mesh.box(1.080, 2.025, -2.98, 1.281, 2.076, -2.54, shaded)
    mesh.box(1.249, 1.713, -2.927, 1.269, 1.999, -2.593, steel)
    mesh.box(1.268, 1.737, -2.905, 1.276, 1.974, -2.615, "355952")
    mesh.box(1.276, 1.882, -2.877, 1.280, 1.895, -2.643, "8baf85")
    mesh.box(1.276, 1.794, -2.853, 1.280, 1.807, -2.661, "588466")
    for i, color in enumerate(("d0a15a", "54a8a8", "946f9b", "78a174", "5c80b4", "cac6aa")):
        y = 1.535 + .027 * i
        mesh.box(1.249, y - .008, -2.843, 1.284, y + .008, -2.677, color)
    mesh.box(-.968, 1.24, .452, -.818, 2.469, .609, frame)
    mesh.lathe([(2.35, .080, steel), (2.406, .080, "777b6b"), (2.91, .056, frame),
                (2.967, .063, seam)], lambda y, u, v: (-.893 + v, y, .536 + u), 16)

    # Cast sump, bellhousing, gearbox, and transfer case sit between the rails.
    sump_outline = [(-.347, 1.128), (-.317, .755), (-.234, .664), (.228, .664),
                    (.321, .755), (.352, 1.128)]
    def sump_section(z, scale):
        return [(x * scale, y, z) for x, y in sump_outline]
    mesh.loft(sump_section(1.567, .93), sump_section(2.973, 1), "454e46")
    mesh.box(-.335, .751, 1.577, .335, .785, 2.965, "5c6559")
    for z in (1.750, 1.947, 2.144, 2.341, 2.538, 2.735, 2.905):
        mesh.box(-.221, .652, z - .019, .215, .677, z + .015, "5c665c")
    mesh.lathe([(1.184, .207, frame), (1.238, .259, "59645a"),
                (1.568, .302, steel), (1.655, .331, "505e52")],
               lambda z, u, v: (u, .930 + v, z), 16)
    mesh.box(-.235, .674, .559, .239, .991, 1.273, "4e594f")
    mesh.box(-.295, .544, .338, .267, .897, .622, "58645a")
    mesh.box(-.554, .641, .410, .554, .733, .566, shaded)
    for x in (-.470, .470):
        mesh.box(x - .102, .668, .365, x + .102, .823, .629, frame)
    for x in (-.216, -.095, .026, .147):
        mesh.box(x, .523, .387, x + .027, .556, .588, "697467")

    # The main leaves run from axle seat to axle seat across the trunnion.
    center = (TRUCK_AXLES[1][1] + TRUCK_AXLES[2][1]) * .5
    truck_bushing(mesh, 0, .493, center, .075, 1.24)
    for side in (-1, 1):
        x = side * .616
        mesh.box(x - .090, .493, center - .172, x + .090, .891, center + .172, shaded)
        mesh.box(x - .113, .613, center - .174, x + .113, .665, center + .174, frame)
        truck_bushing(mesh, x, .497, center, .105, .289)
        truck_leaf_pack(mesh, x, center, .592, .815, -.077, 13)
        for offset in (-.148, .148):
            z = center + offset
            mesh.box(x - .087, .438, z - .022, x + .087, .452, z + .022, steel)
            for leg in (-.082, .082):
                xx = x + leg
                mesh.box(xx - .010, .446, z - .011, xx + .010, .647, z + .011, steel)
                mesh.box(xx - .017, .646, z - .017, xx + .017, .669, z + .017, "778074")
        # Front fixed hangers and rear shackles meet the spring eyes.
        for z, y in ((3.205, .624), (2.095, .577)):
            mesh.box(x - .138, .770, z - .092, x + .138, .924, z + .090, frame)
            for offset in (-.092, .092):
                xx = x + offset
                strip((xx, .854, z + .041), (xx, y, z), .052, .024, shaded)
            truck_bushing(mesh, x, y, z, .047, .218)

    for label, z in TRUCK_AXLES:
        hub = TRUCK_HUB_HEIGHT
        mesh.part(f"axle_{label}", (0, hub, z))
        mesh.lathe([(-1.037, .074, frame), (-.196, .082, frame), (-.163, .152, shaded),
                    (-.104, .186, steel), (.105, .186, shaded), (.167, .146, frame),
                    (.211, .082, frame), (1.037, .074, steel)],
                   lambda x, u, v: (x, hub + u, z + v), 14)
        if label != "r":
            mesh.lathe([(z - .197, .071, seam), (z - .129, .122, steel), (z, .126, shaded)],
                       lambda zz, u, v: (u, hub - .006 + v, zz), 14)
        if label != "f":
            mesh.lathe([(z, .126, shaded), (z + .079, .112, steel), (z + .136, .077, seam)],
                       lambda zz, u, v: (u, hub - .006 + v, zz), 14)
        for side in (-1, 1):
            x = side * .616
            if label != "f":
                # The axle wear pad supports the main leaf under the upper guide.
                direction = -1 if label == "m" else 1
                strip((x, hub + .032, z), (x, .565, z + direction * .646), .037, .042, shaded)
                truck_bushing(mesh, x, .565, z + direction * .646, .059, .157)
                mesh.box(x - .107, hub + .136, z - .125, x + .107, hub + .186, z + .125, steel)
                mesh.box(x - .078, hub + .186, z - .111, x + .078, hub + .201, z + .111, "858c7a")
                for sidewall in (-.084, .084):
                    xx = x + sidewall
                    mesh.box(xx - .018, hub + .177, z - .125, xx + .018, hub + .249, z + .125, shaded)
                mesh.box(x - .105, hub + .237, z - .112, x + .105, hub + .266, z + .112, shaded)
                continue
            mesh.box(x - .095, hub + .039, z - .128, x + .095, hub + .087, z + .128, steel)
            mesh.box(x - .095, hub + .180, z - .125, x + .095, hub + .211, z + .125, shaded)
            for offset in (-.092, .092):
                zz = z + offset
                for leg in (-.081, .081):
                    xx = x + leg
                    mesh.box(xx - .010, hub + .048, zz - .011, xx + .010, hub + .227, zz + .011, steel)
                    mesh.box(xx - .020, hub + .212, zz - .020, xx + .020, hub + .239, zz + .020, "778074")
        for side, tag in ((-1, "r"), (1, "l")):
            mesh.part(f"wheel_{label}{tag}", (side * TRUCK_HALF_TRACK, hub, z))
            truck_wheel(mesh, side, z)

    pinion_height = TRUCK_HUB_HEIGHT - .006
    truck_prop_shaft(mesh, "fore", (0, .615, .660), (0, pinion_height, TRUCK_AXLES[0][1] - .177), "body", "axle_f")
    truck_prop_shaft(mesh, "main", (0, pinion_height, TRUCK_AXLES[1][1] + .130), (0, .609, .322), "axle_m", "body")
    truck_prop_shaft(mesh, "tandem", (0, pinion_height, TRUCK_AXLES[2][1] + .130),
                     (0, pinion_height, TRUCK_AXLES[1][1] - .178), "axle_r", "axle_m")
    for side, tag in ((-1, "r"), (1, "l")):
        x = side * .616
        for label, hanger_y, hanger_z, seat_z in (("front", .624, 3.205, 2.70),
                                                   ("back", .577, 2.095, 2.60)):
            truck_front_spring(mesh, f"{label}_{tag}", x, (x, hanger_y, hanger_z),
                               (x, TRUCK_HUB_HEIGHT + .138, seat_z))
    return mesh


def howitzer():
    mesh = Mesh()
    olive, edge, dark, steel = "64694b", "777b57", "34382e", "5b6258"
    # Welded carriage, wide crossmember and wishbone tongue.
    mesh.box(-.67, .56, -.88, .67, .78, .79, olive)
    mesh.box(-.91, .48, -.24, .91, .65, .24, dark)
    for side in (-1, 1):
        outer = side * .58
        a = [(outer - .08, .58, .53), (outer + .08, .58, .53),
             (outer + .08, .74, .53), (outer - .08, .74, .53)]
        b = [(side * .12 - .08, .62, 2.12), (side * .12 + .08, .62, 2.12),
             (side * .12 + .08, .76, 2.12), (side * .12 - .08, .76, 2.12)]
        mesh.loft(a, b, olive)
        mesh.box(outer - .12, .26, -.95, outer + .12, .57, -.72, dark)
        for z in (-.36, .36):
            mesh.box(outer - .07, .51, z - .095, outer + .07, .83, z + .095, steel)
        mesh.box(outer - .075, .72, -.55, outer + .075, .83, .52, edge)
    mesh.box(-.25, .63, 1.96, .25, .80, 2.22, edge)
    mesh.box(-.085, .15, 1.81, .085, .68, 1.97, dark)
    mesh.box(-.14, .11, 1.72, .14, .17, 2.00, dark)
    # Closed eye with an open center and outward-facing inner and outer walls.
    mesh.lathe([(.64, .082, steel), (.64, .146, steel), (.652, .152, steel),
                (.704, .152, steel), (.716, .146, steel), (.716, .082, dark),
                (.64, .082, dark)], lambda y, x, z: (x, y, z + 2.26), 24,
               reverse=True, closed=True)
    mesh.lathe([(.77, .54, dark), (.95, .54, olive), (1.02, .46, edge)],
               lambda y, x, z: (x, y, z), 28, reverse=True)
    for i in range(12):
        x, z = .46 * cos(tau * i / 12), .46 * sin(tau * i / 12)
        mesh.box(x - .026, .958, z - .026, x + .026, 1.015, z + .026, steel)

    # The legs are built at their folded pose. The native hinge carries each mesh and pad together.
    leg_y, leg_z, leg_length = .61, -1.08, 1.015
    deployed = radians(131)
    mesh.box(-.75, .48, -1.16, .75, .585, -.80, dark)
    mesh.box(-.115, .55, -1.187, .115, .71, -1.102, olive)
    mesh.box(-.086, .574, -1.202, .086, .684, -1.187, dark)
    mesh.box(-.022, .605, -1.224, .022, .654, -1.200, steel)
    mesh.box(-.061, .640, -1.235, .061, .678, -1.213, "a68e49")
    for side in (-1, 1):
        x = side * .66
        for z0, z1 in ((-1.194, -1.132), (-1.028, -.966)):
            mesh.box(x - .115, .539, z0, x + .115, .695, z1, olive)
        mesh.lathe([(-1.211, .052, dark), (-.949, .052, dark)], lambda z, u, v: (x + u, leg_y + v, z), 16)

    for side, name in ((-1, "leg_left"), (1, "leg_right")):
        x = side * .66
        mesh.part(name, (x, leg_y, leg_z))
        mesh.box(x - .075, leg_y, leg_z - .049, x + .075, leg_y + .53, leg_z + .049, olive)
        mesh.box(x - .054, leg_y + .49, leg_z - .037, x + .054, leg_y + leg_length, leg_z + .037, steel)
        for band in (.55, .70, .85):
            mesh.box(x - .056, leg_y + band, leg_z - .04, x + .056, leg_y + band + .028, leg_z + .04, "a68e49")

        def shoe(u, v, z):
            return (x + u * cos(deployed) - side * v * sin(deployed),
                    leg_y + leg_length + side * u * sin(deployed) + v * cos(deployed), leg_z + z)

        pad = [(-.111, -.097), (.111, -.097), (.138, -.071), (.138, .071),
               (.111, .097), (-.111, .097), (-.138, .071), (-.138, -.071)]
        mesh.loft([shoe(u, -.038, z) for u, z in pad],
                  [shoe(u * .85, .027, z * .88) for u, z in pad], dark)

    for index, side in enumerate((-1, 1)):
        x, y = side * .94, .57
        mesh.part(f"wheel_{index}", (x, y, 0))
        tire = [(-.19, .392, "2d3029"), (-.167, .49, "3a3b30"), (-.116, .545, "32342c"),
                (.116, .545, "32342c"), (.167, .49, "3a3b30"), (.19, .392, "2d3029")]
        mesh.lathe(tire, lambda a, b, c: (x + a, y + b, c), 32)
        for face in (-1, 1):
            rim = [(face * a, r, c) for a, r, c in
                   ((.188, .298, olive), (.208, .293, edge), (.216, .255, dark),
                    (.194, .217, olive), (.202, .15, steel), (.246, .12, dark),
                    (.250, .087, olive))]
            mesh.lathe(rim, lambda a, b, c: (x + a, y + b, c), 24, reverse=face < 0)
            for i in range(8):
                b, c = .173 * cos(tau * i / 8), .173 * sin(tau * i / 8)
                mesh.box(x + face * .21 - .013, y + b - .019, c - .019,
                         x + face * .21 + .013, y + b + .019, c + .019, steel)
        for i in range(28):
            angle = tau * i / 28
            for row in (-1, 1):
                corners = []
                for radius in (.536, .570):
                    corners.append([(x + row * .085 + dx, y + radius * cos(angle + phi + row * dx),
                                     radius * sin(angle + phi + row * dx))
                                    for dx, phi in ((-.073, -.079), (.073, -.079), (.073, .079), (-.073, .079))])
                mesh.loft(*corners, "3a3c32" if i % 2 else "32352c")

    mesh.hinge("traverse", (0, 1.02, 0), (0, .16, 0))
    for side in (-1, 1):
        x = side * .54
        mesh.box(x - .16, 1.00, -.39, x + .16, 1.25, .44, olive)
        mesh.box(x - .08, 1.12, -.16, x + .08, 1.84, .36, dark)
        shield = [(-.79, 1.16), (-.79, 1.74), (-.62, 2.03), (-.29, 1.97), (-.24, 1.44), (-.29, 1.17)]
        a = [(side * x, y, -.34 + .27 * (y - 1.15)) for x, y in shield]
        b = [(x, y, z + .08) for x, y, z in a]
        mesh.loft(a, b, olive)
        mesh.box(x - .18, 1.21, .42, x + .18, 1.45, .62, dark)
        mesh.box(x - .16, 1.25, .61, x + .16, 1.41, .64, edge)
    mesh.box(.31, 1.25, .640, .57, 1.37, .657, "31483e")
    mesh.box(.34, 1.286, .658, .48, 1.305, .669, "7ad294")
    mesh.box(.506, 1.276, .658, .548, 1.317, .669, "c6a54a")

    mesh.part("barrel", (0, 1.80, -.04), "traverse")
    mesh.markers["barrel_axis"] = ("barrel", (.16, 0, 0))
    mesh.box(-.265, 1.57, -.54, .265, 2.04, .54, olive)
    mesh.box(-.233, 1.62, .54, .233, 1.99, .61, dark)
    for side in (-1, 1):
        mesh.lathe([(-.96, .047, steel), (-.46, .05, olive), (.25, .074, dark), (.42, .065, steel)],
                   lambda z, x, y: (side * .18 + x, 1.56 + y, z), 14)

    mesh.part("recoil_tube", (0, 1.80, -.04), "barrel")
    barrel = [(-.14, .18, dark), (-.28, .205, edge), (-.52, .205, olive),
              (-.62, .236, edge), (-.83, .236, olive), (-1.05, .181, olive),
              (-2.26, .141, steel), (-2.50, .146, olive), (-2.53, .199, edge),
              (-2.79, .199, olive), (-2.84, .176, steel), (-2.84, .108, dark),
              (-2.60, .108, "232821")]
    mesh.lathe(barrel, lambda z, x, y: (x, 1.80 + y, z), 28, reverse=True)
    return mesh


def howitzer_round():
    mesh = Mesh()
    mesh.lathe([(-.32, .028, "e2ad5e"), (-.25, .087, "6b7156"), (-.10, .122, "747a5c"),
                (-.065, .122, "d8b06a"), (-.013, .122, "6a7051"), (.24, .122, "534e3a"),
                (.26, .130, "5a5d45"), (.30, .130, "4b4c3b")],
               lambda z, x, y: (x, .130 + y, z), 24)
    return mesh


def attach_mesh_parts(path, parents, pivots, markers, nodes, sdk_mesh):
    # The SDK OBJ writer accepts pivots but emits root parts. Convert the
    # requested children to parent-local pivots without moving their vertices.
    model = sdk_mesh.load(path)
    data = bytearray(model["data"])
    magic, version, n_parts, n_ranges, n_vertices, n_indices = sdk_mesh.HEAD.unpack_from(data)
    actual = {part["name"]: part for part in model["parts"]}
    indices, records = {}, bytearray()
    def add(name):
        if name in indices:
            return
        parent = parents.get(name)
        if parent is not None:
            add(parent)
        part = actual.get(name)
        origin = part["pivot"] if part else nodes[name]
        parent_origin = pivots.get(parent, (0, 0, 0))
        local = tuple(a - b for a, b in zip(origin, parent_origin))
        indices[name] = len(indices)
        records.extend(sdk_mesh.PART.pack(name.encode(), indices.get(parent, -1), *local,
                                          *(part["quat"] if part else (0, 0, 0, 1))))
    for name in actual:
        add(name)
    for name, (parent, axis) in markers.items():
        records.extend(sdk_mesh.PART.pack(name.encode(), indices[parent], *axis, 0, 0, 0, 1))
    header = sdk_mesh.HEAD.pack(magic, version, len(indices) + len(markers), n_ranges, n_vertices, n_indices)
    ranges = b"".join(sdk_mesh.RANGE.pack(indices[model["parts"][i]["name"]], *args)
                      for i, *args in model["ranges"])
    path.write_bytes(header + records + ranges + data[model["verts_at"]:])


def main():
    sdk = Path(sys.argv[1]).resolve()
    sys.path.insert(0, str(sdk / "tools"))
    import dt_mesh

    output = Path(__file__).parent / "official" / "blasting_field_gear"
    output.mkdir(parents=True, exist_ok=True)
    models = {"dtb_box": box(), "dtb_digital": box(digital=True), "dtb_spool": spool(),
              "dtb100": small_bomb(.92, .18), "dtb500": mark82_model(),
              "dtb_cr100": supply_crate(False), "dtb_cr500": supply_crate(True), "dtb_m923": ammo_truck(),
              "dtb_howitzer": howitzer(), "dtb_round": howitzer_round()}
    with TemporaryDirectory() as temp:
        for name, model in models.items():
            if len(sys.argv) > 2 and name not in sys.argv[2:]:
                continue
            obj = Path(temp) / f"{name}.obj"
            obj.write_text("\n".join(model.lines), encoding="utf-8")
            path = output / f"{name}.mesh"
            dt_mesh.obj_to_mesh(str(obj), str(path), pivots=model.pivots)
            if model.parents or model.markers:
                attach_mesh_parts(path, model.parents, model.pivots, model.markers, model.nodes, dt_mesh)


if __name__ == "__main__":
    main()
