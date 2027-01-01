#include "map.hpp"

#include <algorithm>

namespace sim {

std::vector<Rect> subtractRects(Rect whole, const std::vector<Rect>& holes) {
    // Cut the rectangle into columns at every hole edge. In each column, the solid part is
    // what no hole covers. Neighbouring columns with the same solid part are merged.
    std::vector<float> cuts{whole.u0, whole.u1};
    for (const Rect& h : holes)
        for (const float u : {h.u0, h.u1})
            if (u > whole.u0 && u < whole.u1) cuts.push_back(u);
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());

    std::vector<Rect> out;
    std::vector<Rect> previous;  // the last column's pieces, for merging
    for (std::size_t i = 0; i + 1 < cuts.size(); ++i) {
        const float a = cuts[i], b = cuts[i + 1], mid = (a + b) / 2;
        std::vector<std::pair<float, float>> covered;
        for (const Rect& h : holes)
            if (h.u0 < mid && h.u1 > mid) covered.push_back({std::max(h.v0, whole.v0), std::min(h.v1, whole.v1)});
        std::sort(covered.begin(), covered.end());
        std::vector<Rect> column;
        float v = whole.v0;
        for (const auto& [c0, c1] : covered) {
            if (c0 > v) column.push_back({a, b, v, c0});
            v = std::max(v, c1);
        }
        if (v < whole.v1) column.push_back({a, b, v, whole.v1});

        bool same = column.size() == previous.size();
        for (std::size_t k = 0; same && k < column.size(); ++k)
            same = column[k].v0 == previous[k].v0 && column[k].v1 == previous[k].v1;
        if (same && !column.empty()) {
            for (std::size_t k = 0; k < column.size(); ++k) out[out.size() - column.size() + k].u1 = b;
        } else {
            out.insert(out.end(), column.begin(), column.end());
        }
        previous = column;
    }
    return out;
}

World ArenaMap::makeWorld(std::uint64_t seed) const {
    World w(solids, seed);
    w.ramps = ramps;
    w.ropes = ropes;
    w.doors = doors;
    w.resetDoors();
    return w;
}

namespace {

// Half a turn around the centre: (x, z) -> (-x, -z).
Box turned(const Box& b) { return {{-b.max.x, b.min.y, -b.max.z}, {-b.min.x, b.max.y, -b.min.z}}; }
Vec3 turned(Vec3 p) { return {-p.x, p.y, -p.z}; }
Ramp turned(Ramp r) {
    const Box b = turned(Box{r.min, r.max});
    r.min = b.min;
    r.max = b.max;
    r.upTowardsMax = !r.upTowardsMax;
    return r;
}
Rope turned(Rope r) {
    r.a = turned(r.a);
    r.b = turned(r.b);
    r.exit = turned(r.exit);
    return r;
}
Door turned(Door d) {
    d.hinge = turned(d.hinge);
    d.width = -d.width;
    return d;
}

// An opening in a wall: a span along the wall, from `bottom` to `top`.
struct Opening {
    float centre, width, bottom, top;
};

class Builder {
public:
    explicit Builder(ArenaMap& map) : m_(map) {}

    // Adds a box and its twin half a turn round.
    void pair(const Box& b, Surface s, int tint = 0) {
        add(b, s, tint);
        add(turned(b), s, tint);
    }
    void add(const Box& b, Surface s, int tint = 0) {
        m_.solids.push_back(b);
        m_.surfaces.push_back(s);
        m_.tints.push_back(tint);
    }

    // A wall running along X (at z0..z1) or along Z (at x0..x1), with openings cut out.
    void wallAlongX(float x0, float x1, float z0, float z1, float y0, float y1,
                    const std::vector<Opening>& openings, Surface s) {
        for (const Rect& r : cut(x0, x1, y0, y1, openings))
            pair({{r.u0, r.v0, z0}, {r.u1, r.v1, z1}}, s);
    }
    void wallAlongZ(float z0, float z1, float x0, float x1, float y0, float y1,
                    const std::vector<Opening>& openings, Surface s) {
        for (const Rect& r : cut(z0, z1, y0, y1, openings))
            pair({{x0, r.v0, r.u0}, {x1, r.v1, r.u1}}, s);
    }

    // A horizontal slab from y0 to y1 over a rectangle, with holes (u = x, v = z).
    void slab(Rect area, const std::vector<Rect>& holes, float y0, float y1, Surface s, bool twin) {
        for (const Rect& r : subtractRects(area, holes)) {
            const Box b{{r.u0, y0, r.v0}, {r.u1, y1, r.v1}};
            if (twin) pair(b, s);
            else add(b, s);
        }
    }

private:
    static std::vector<Rect> cut(float u0, float u1, float v0, float v1, const std::vector<Opening>& openings) {
        std::vector<Rect> holes;
        for (const Opening& o : openings)
            holes.push_back({o.centre - o.width / 2, o.centre + o.width / 2, o.bottom, o.top});
        return subtractRects({u0, u1, v0, v1}, holes);
    }

    ArenaMap& m_;
};

Box box(float x0, float x1, float y0, float y1, float z0, float z1) { return {{x0, y0, z0}, {x1, y1, z1}}; }

}  // namespace

// Coordinates: the west team (0) starts at x = -34, the east team (1) at x = +34.
// Everything below is the west and north half; Builder::pair adds its twin.
// Doors and windows are centred on half metres, which is where the bots' map of the
// level puts its points, so a bot fits through every opening.
ArenaMap makeBananaworks() {
    ArenaMap m;
    m.name = "Bananaworks";
    Builder b(m);

    // ---- Ground and boundary -----------------------------------------------------------
    m.bounds = box(-38, 38, -1, 0, -26, 26);
    b.add(m.bounds, Surface::Ground);
    b.pair(box(-39, 39, 0, 8, 26, 27), Surface::Boundary);    // north, and south
    b.pair(box(-39, -38, 0, 8, -26, 26), Surface::Boundary);  // west, and east

    // ---- The Packhouse: 20 x 14 m, walls 0.4 m thick, two storeys and a roof ------------
    constexpr float kWallTop = 7.0f, kFloor = 3.7f, kRoof = 7.3f;
    const Opening door{0, 1.6f, 0, 2.4f};
    const auto at = [](Opening o, float centre) { o.centre = centre; return o; };
    const Opening upperWindow{0, 1.8f, kFloor + 1.0f, 6.6f};
    const Opening vaultWindow{0, 1.8f, 1.0f, 2.9f};  // low enough to vault through

    // West wall (and the east wall): a door, and two upper windows.
    b.wallAlongZ(-7, 7, -10, -9.6f, 0, kWallTop,
                 {at(door, -3.5f), at(upperWindow, -4.5f), at(upperWindow, 3.5f)}, Surface::Concrete);
    // North wall (and the south wall): a door, a vault window, two upper windows.
    b.wallAlongX(-9.6f, 9.6f, 6.6f, 7, 0, kWallTop,
                 {at(door, 4.5f), at(vaultWindow, 7.5f), at(upperWindow, -0.5f), at(upperWindow, 6.5f)},
                 Surface::Concrete);

    // Doors, hinged at one side of each doorway.
    Door west;
    west.hinge = {-9.8f, 0, -4.3f};
    west.along = 2;
    west.width = 1.6f;
    Door north;
    north.hinge = {3.7f, 0, 6.8f};
    north.along = 0;
    north.width = 1.6f;
    for (const Door& d : {west, north}) {
        m.doors.push_back(d);
        m.doors.push_back(turned(d));
    }

    // Stairs: a ramp along the inside of the north wall, climbing east to the upper floor.
    // Its foot stands clear of the west wall so you can walk on at the bottom.
    Ramp stairs{{-8.4f, 0, 4.6f}, {-1.6f, kFloor, 6.6f}};
    stairs.axis = 0;
    stairs.upTowardsMax = true;
    m.ramps.push_back(stairs);
    m.ramps.push_back(turned(stairs));

    // The upper floor, with holes over both stairwells and the atrium in the middle.
    const Rect stairHole{-8.4f, -1.6f, 4.6f, 6.6f};
    const Rect atrium{-2, 2, -2, 2};
    const auto turnedRect = [](Rect r) { return Rect{-r.u1, -r.u0, -r.v1, -r.v0}; };
    b.slab({-9.6f, 9.6f, -6.6f, 6.6f}, {stairHole, turnedRect(stairHole), atrium}, kFloor - 0.3f, kFloor,
           Surface::Slab, false);

    // The roof, with a hatch at each end, and a low parapet with a gap where each rope ends.
    const Rect hatch{4.8f, 7.2f, -1.6f, 2.0f};
    b.slab({-10, 10, -7, 7}, {hatch, turnedRect(hatch)}, kWallTop, kRoof, Surface::Roof, false);
    b.wallAlongX(-10, 10, 6.7f, 7, kRoof, kRoof + 0.9f, {{-2.5f, 2.0f, kRoof, kRoof + 0.9f}}, Surface::Trim);
    b.wallAlongZ(-6.7f, 6.7f, -10, -9.7f, kRoof, kRoof + 0.9f, {}, Surface::Trim);
    b.pair(box(-6, -4.2f, kRoof, kRoof + 1.2f, 2.4f, 4.0f), Surface::Metal);  // air units: roof cover
    b.pair(box(-1.0f, 1.0f, kRoof, kRoof + 1.2f, -5.6f, -4.4f), Surface::Metal);

    // Climbing ropes up the north and south walls, ending at the parapet gap.
    Rope rope{{-2.5f, 0.3f, 7.6f}, {-2.5f, 8.45f, 7.6f}, true, {-2.5f, kRoof, 5.8f}};
    m.ropes.push_back(rope);
    m.ropes.push_back(turned(rope));

    // Inside, ground floor: the atrium climb (small crate, big crate, then up through the
    // hole to the upper floor) and packing tables to fight around.
    b.add(box(-0.8f, 0.8f, 0, 2.1f, -0.8f, 0.8f), Surface::Crate);
    b.pair(box(0.8f, 2.0f, 0, 1.05f, -0.6f, 0.6f), Surface::Crate);
    b.pair(box(-6.6f, -3.6f, 0, 1.0f, -2.2f, -1.0f), Surface::Crate);
    b.pair(box(-6.0f, -5.4f, 0, kFloor - 0.3f, 1.4f, 2.0f), Surface::Concrete);  // a pillar

    // Upper floor: a room in the north-east corner with a door and an open doorway, and
    // crates under each roof hatch (step, big crate, roof).
    b.wallAlongX(4.0f, 9.6f, 2.3f, 2.7f, kFloor, kWallTop, {{6.5f, 1.6f, kFloor, kFloor + 2.4f}}, Surface::Concrete);
    b.wallAlongZ(2.7f, 6.6f, 3.8f, 4.2f, kFloor, kWallTop, {{4.5f, 1.6f, kFloor, kFloor + 2.4f}},
                 Surface::Concrete);
    Door room;
    room.hinge = {5.7f, kFloor, 2.5f};
    room.along = 0;
    room.width = 1.6f;
    m.doors.push_back(room);
    m.doors.push_back(turned(room));
    b.pair(box(5.2f, 6.8f, kFloor, kFloor + 2.4f, 0.2f, 1.8f), Surface::Crate);
    b.pair(box(5.2f, 6.8f, kFloor, kFloor + 1.2f, -1.4f, 0.2f), Surface::Crate);
    b.pair(box(-3.6f, -2.6f, kFloor, kFloor + 1.1f, -3.4f, -2.0f), Surface::Crate);  // cover by the atrium

    // ---- The yard (west and north half) -------------------------------------------------
    // Climb to the west upper window: a step crate, then a tall container against the wall.
    b.pair(box(-12, -10, 0, 3.1f, 1.1f, 5.9f), Surface::Container, 1);
    b.pair(box(-14, -12, 0, 1.5f, 4.0f, 5.9f), Surface::Crate);
    b.pair(box(-15.2f, -14.6f, 0, 1.2f, -5.4f, -1.8f), Surface::Concrete);  // low wall by the door

    // Spawn: a low wall to vault and two pillars, so nobody is shot as they appear.
    b.pair(box(-30.4f, -29.6f, 0, 1.2f, -3, 3), Surface::Concrete);
    b.pair(box(-30.6f, -29.4f, 0, 3.2f, -6.6f, -5.0f), Surface::Concrete);
    b.pair(box(-30.6f, -29.4f, 0, 3.2f, 5.0f, 6.6f), Surface::Concrete);

    // Containers, a tall tank, low walls and crates.
    b.pair(box(-24, -18, 0, 2.6f, 9, 11.4f), Surface::Container, 2);
    b.pair(box(-23.2f, -20.8f, 0, 2.6f, -15, -9), Surface::Container, 3);
    b.pair(box(-6, 0, 0, 2.6f, 16, 18.4f), Surface::Container, 4);
    b.pair(box(0, 1.6f, 0, 1.3f, 16.4f, 18.0f), Surface::Crate);  // step onto it
    b.pair(box(-18, -14, 0, 5.0f, 17, 21), Surface::Metal);       // the tank
    b.pair(box(-19.0f, -18.4f, 0, 1.2f, -3, 3), Surface::Concrete);
    b.pair(box(5, 11, 0, 1.2f, 12, 12.6f), Surface::Concrete);
    b.pair(box(-12, -10.4f, 0, 0.95f, 11, 12.6f), Surface::Crate);
    b.pair(box(-27, -25.4f, 0, 0.95f, 5, 6.6f), Surface::Crate);
    b.pair(box(-14.8f, -13.2f, 0, 0.95f, -9, -7.4f), Surface::Crate);

    // A ramp up onto the north-west container, to fight from its roof.
    Ramp up{{-18, 0, 9.2f}, {-13.4f, 2.6f, 11.2f}};
    up.axis = 0;
    up.upTowardsMax = false;  // high end against the container at x = -18
    m.ramps.push_back(up);
    m.ramps.push_back(turned(up));

    // ---- Teams ------------------------------------------------------------------------
    // On half metres, like the points of the bots' map. On whole ones the nearest point was a
    // metre further forward for the west team, which got it the first shot more often.
    m.spawns[0] = {{-34.5f, 0.01f, -2.5f}, {-34.5f, 0.01f, 0.5f}, {-34.5f, 0.01f, 3.5f}};
    for (const Vec3 p : m.spawns[0]) m.spawns[1].push_back(turned(p));
    m.spawnYaw = {kPi / 2, -kPi / 2};  // facing the Packhouse
    // The strip behind the low wall and its two pillars, out to the boundary.
    m.spawnRooms[0] = box(-37.6f, -31.0f, -1, 8, -6.0f, 6.0f);
    m.spawnRooms[1] = turned(m.spawnRooms[0]);
    m.longshotSpot = {0, kRoof, 0};  // the middle of the roof, the same climb for both teams
    // Search and destroy sites: A in the open north yard behind the long container, B its twin
    // in the south. Each is 7 x 6 m of open ground, centred on half metres.
    m.sites[0] = box(-3.5f, 3.5f, 0, 3, 18.5f, 24.5f);
    m.sites[1] = turned(m.sites[0]);
    return m;
}

}  // namespace sim
