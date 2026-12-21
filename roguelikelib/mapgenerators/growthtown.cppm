module;
export module rl.mapgenerators.growthtown;
export import rl.mapgenerators.biomes;
import rl.map;
import rl.maputils;
import rl.matrix;
import rl.position;
import rl.randomness;
import std;

namespace RL
{
namespace
{
// Join waypoints with cardinal steps; diagonals must not disconnect roads.
void TownRoad(CMap& map, Position from, Position to, int radius = 0)
{
    const auto line = from.BuildBresenhamLine(to);
    auto paint = [&](Position p) {
        for (int dy = -radius; dy <= radius; ++dy) {
            for (int dx = -radius; dx <= radius; ++dx) {
                const auto x = p.x + dx, y = p.y + dy;
                if (x < map.getWidth() && y < map.getHeight()) {
                    map.SetCell(x, y, "corridor");
                }
            }
        }
    };
    paint(from);
    for (auto p : line) {
        if (p.x != from.x && p.y != from.y) {
            paint(Position(p.x, from.y));
        }
        paint(p);
        from = p;
    }
}
} // namespace

/**
 * @brief Fills a map with a walled market town and applies a biome outside the walls.
 *
 * Nonempty maps with either dimension below 19 receive simple crossing paths.
 * Empty maps return immediately. Both cases produce zero buildings and gates.
 *
 * @param[in,out] map Destination map, overwritten by the generator.
 * @param surrounding_biome Terrain applied outside the town on a full-size map.
 * @param number_of_buildings Maximum number of buildings to place. The layout may fit fewer.
 * @param[out] town_gates Optional vector, cleared before use and filled with map-local
 *                        corridor positions at the rampart openings.
 * @param narrowest_room The narrowest a building may be inside, in cells. At 1, narrow
 *                       sheds with a room one cell wide fill back plots too small for a
 *                       house; at 3, only houses are built, and such plots stay open.
 * @return Buildings with inclusive wall corners and street-facing doors.
 */
export std::vector<SBuilding> CreateGrowthTown(CMap& map, const TerrainBiome& surrounding_biome,
                                              std::size_t number_of_buildings = 80,
                                              std::vector<Position>* town_gates = nullptr,
                                              std::size_t narrowest_room = 1)
{
    if (town_gates) {
        town_gates->clear();
    }
    map.Clear("grass");
    const auto width = map.getWidth(), height = map.getHeight();
    if (width == 0 || height == 0) {
        return {};
    }
    if (width < 19 || height < 19) {
        TownRoad(map, Position(0, height / 2), Position(width - 1, height / 2));
        TownRoad(map, Position(width / 2, 0), Position(width / 2, height - 1));
        return {};
    }
    const double cx = (width - 1) / 2.0, cy = (height - 1) / 2.0;
    const double rx = cx - 2, ry = cy - 2;
    const double phase = RandomFloat(0, 6.2831853f);
    std::vector<bool> inside(width * height);
    // A gently uneven oval avoids an axis-aligned town boundary.
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            const double dx = (x - cx) / rx, dy = (y - cy) / ry;
            const double angle = std::atan2(dy, dx);
            const double edge = 0.94 + 0.045 * std::sin(3 * angle + phase) + 0.025 * std::cos(5 * angle - phase);
            inside[y * width + x] = dx * dx + dy * dy < edge * edge;
        }
    }
    // Overlap the stepped ramparts: use the whole eight-cell boundary,
    // so diagonal movement cannot squeeze between corner-touching walls.
    for (std::size_t y = 1; y + 1 < height; ++y) {
        for (std::size_t x = 1; x + 1 < width; ++x) {
            if (!inside[y * width + x]) {
                continue;
            }
            bool boundary = false;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    boundary |= !inside[(y + dy) * width + x + dx];
                }
            }
            if (boundary) {
                map.SetCell(x, y, "wall");
            }
        }
    }
    const Position market(width / 2 + Random(5) - 2, height / 2 + Random(5) - 2);
    for (auto y = market.y - 2; y <= market.y + 2; ++y) {
        for (auto x = market.x - 3; x <= market.x + 3; ++x) {
            map.SetCell(x, y, "corridor");
        }
    }
    // Four gate roads bend around offset waypoints on their way to market.
    const std::array gates{Position(0, height / 2), Position(width - 1, height / 2),
                           Position(width / 2, 0), Position(width / 2, height - 1)};
    for (const auto gate : gates) {
        const Position bend((market.x + gate.x) / 2 + Random(5) - 2,
                            (market.y + gate.y) / 2 + Random(5) - 2);
        TownRoad(map, market, bend, 1);
        TownRoad(map, bend, gate, 1);
    }
    // Main roads and the market are kept clear permanently. Lesser lanes
    // may be rerouted around a new house's one-cell perimeter passage.
    std::vector<bool> main_road(width * height);
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            main_road[y * width + x] = map.get(x, y).getType() == "corridor";
        }
    }
    // An uneven inner loop connects the quarters without making grid blocks.
    constexpr int segments = 12;
    std::array<Position, segments> ring;
    for (int i = 0; i < segments; ++i) {
        const double angle = i * 6.283185307179586 / segments;
        const double scale = RandomFloat(0.55f, 0.69f);
        ring[i] = Position(static_cast<std::size_t>(cx + rx * scale * std::cos(angle)),
                           static_cast<std::size_t>(cy + ry * scale * std::sin(angle)));
    }
    for (int i = 0; i < segments; ++i) {
        TownRoad(map, ring[i], ring[(i + 1) % segments]);
    }
    // Tie the loop to the centre explicitly, even if bent gate roads miss it.
    TownRoad(map, market, ring[Random(segments)]);
    // Short winding lanes branch out into the quarters, creating varied plots.
    for (int i = 0; i < segments; i += 2) {
        const Position start = ring[i];
        const Position end((start.x + market.x) / 2 + Random(5) - 2,
                           (start.y + market.y) / 2 + Random(5) - 2);
        TownRoad(map, start, end);
    }
    // Keep the three-tile arteries inside the town, but narrow each
    // opening through the ramparts to two parallel rows or columns.
    std::array<Position, 4> gate_centres;
    auto boundary_cell = [&](std::size_t x, std::size_t y) {
        if (!inside[y * width + x]) {
            return false;
        }
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (!inside[(y + dy) * width + x + dx]) {
                    return true;
                }
            }
        }
        return false;
    };
    for (std::size_t i = 0; i < gates.size(); ++i) {
        auto nearest = std::numeric_limits<std::size_t>::max();
        for (std::size_t y = 1; y + 1 < height; ++y) {
            for (std::size_t x = 1; x + 1 < width; ++x) {
                if (boundary_cell(x, y) && map.get(x, y).getType() == "corridor") {
                    const auto distance = Position(x, y).Distance(gates[i]);
                    if (distance < nearest) {
                        nearest = distance;
                        gate_centres[i] = Position(x, y);
                    }
                }
            }
        }
    }
    // A gate's two lanes pass through the ramparts side by side, between
    // straight walls, so that a pair of doors may close it: where the
    // outline steps at a gate, push it out across the two lanes and the
    // cell to either side of them, to the outermost of those four rows (or
    // columns). Pushing outward adds rampart on open ground only.
    for (std::size_t i = 0; i < gates.size(); ++i) {
        const auto p = gate_centres[i];
        if (p.x == Position::invalid || p.y == Position::invalid) {
            continue;
        }
        const bool rows = i < 2;
        const std::size_t along = rows ? p.y : p.x;
        const std::size_t length = rows ? height : width;
        const std::size_t across = rows ? width : height;
        if (along < 2 || along + 3 >= length) {
            continue;
        }
        auto is_inside = [&](std::size_t line, std::size_t step) {
            return rows ? inside[line * width + step] : inside[step * width + line];
        };
        auto set_inside = [&](std::size_t line, std::size_t step) {
            if (rows) {
                inside[line * width + step] = true;
            } else {
                inside[step * width + line] = true;
            }
        };
        // The first inside cell of each line from the gate's side - west or
        // north from the low end, east or south from the high end - and the
        // outermost of them
        const bool low = i == 0 || i == 2;
        std::array<std::size_t, 4> edges{};
        std::size_t outermost = low ? across : 0;
        for (std::size_t k = 0; k < 4; ++k) {
            const std::size_t line = along - 1 + k;
            std::size_t edge = low ? across : 0;
            if (low) {
                for (std::size_t step = 0; step < across; ++step) {
                    if (is_inside(line, step)) {
                        edge = step;
                        break;
                    }
                }
                outermost = std::min(outermost, edge);
            } else {
                for (std::size_t step = across; step-- > 0;) {
                    if (is_inside(line, step)) {
                        edge = step;
                        break;
                    }
                }
                outermost = std::max(outermost, edge);
            }
            edges[k] = edge;
        }
        if (outermost == 0 || outermost + 1 >= across) {
            continue;
        }
        for (std::size_t k = 0; k < 4; ++k) {
            const std::size_t line = along - 1 + k;
            if (low) {
                for (std::size_t step = outermost; step < edges[k] && step < across; ++step) {
                    set_inside(line, step);
                }
            } else {
                for (std::size_t step = edges[k] + 1; step <= outermost; ++step) {
                    set_inside(line, step);
                }
            }
        }
    }
    // The cells of the gates' lanes through the ramparts
    std::vector<bool> lane(width * height);
    for (std::size_t y = 1; y + 1 < height; ++y) {
        for (std::size_t x = 1; x + 1 < width; ++x) {
            if (!boundary_cell(x, y)) {
                continue;
            }
            bool opening = false;
            for (std::size_t i = 0; i < gates.size(); ++i) {
                const auto p = gate_centres[i];
                if (i < 2) {
                    opening |= (i == 0 ? x < width / 2 : x >= width / 2) && (y == p.y || y == p.y + 1);
                } else {
                    opening |= (i == 2 ? y < height / 2 : y >= height / 2) && (x == p.x || x == p.x + 1);
                }
            }
            map.SetCell(x, y, opening ? "corridor" : "wall");
            lane[y * width + x] = opening;
        }
    }
    // Carving a bent gate road can clip a rampart corner. Restore overlap
    // at those junctions too, without bridging the broad gate openings,
    // and never across a gate's lane: beside a gate's straight frame, a
    // stepped rampart may touch it only at a corner.
    bool repaired;
    do {
        repaired = false;
        for (std::size_t y = 0; y + 1 < height; ++y) {
            for (std::size_t x = 0; x + 1 < width; ++x) {
                const bool a = map.get(x, y).getType() == "wall";
                const bool b = map.get(x + 1, y).getType() == "wall";
                const bool c = map.get(x, y + 1).getType() == "wall";
                const bool d = map.get(x + 1, y + 1).getType() == "wall";
                if ((a && d && !b && !c) || (b && c && !a && !d)) {
                    const Position first = a ? Position(x + 1, y) : Position(x, y);
                    const Position second = a ? Position(x, y + 1) : Position(x + 1, y + 1);
                    auto distance = [&](Position p) {
                        const double dx = (p.x - cx) / rx, dy = (p.y - cy) / ry;
                        return dx * dx + dy * dy;
                    };
                    const bool first_lane = lane[first.y * width + first.x];
                    const bool second_lane = lane[second.y * width + second.x];
                    if (first_lane && second_lane) {
                        continue;
                    }
                    const Position walled = first_lane ? second : second_lane ? first :
                                            distance(first) > distance(second) ? first : second;
                    map.SetCell(walled, "wall");
                    repaired = true;
                }
            }
        }
    } while (repaired);
    // The market well is reserved before building placement. Quarter wells
    // are found afterwards, from the squares the buildings actually leave.
    map.SetCell(market, "well");

    struct Frontage { Position road; int dx, dy; };
    std::vector<Frontage> frontages;
    std::vector<bool> queued(width * height * 4);
    constexpr std::array<std::pair<int, int>, 4> directions{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
    auto add_frontages = [&](std::size_t x, std::size_t y, bool back_plot = false) {
        const auto type = map.get(x, y).getType();
        if (!inside[y * width + x] || (type != "corridor" && !(back_plot && type == "grass"))) {
            return;
        }
        for (std::size_t d = 0; d < directions.size(); ++d) {
            const auto index = (y * width + x) * 4 + d;
            if (!queued[index]) {
                queued[index] = true;
                frontages.push_back({Position(x, y), directions[d].first, directions[d].second});
            }
        }
    };
    for (std::size_t y = 1; y + 1 < height; ++y) {
        for (std::size_t x = 1; x + 1 < width; ++x) {
            add_frontages(x, y);
        }
    }
    Shuffle(frontages.begin(), frontages.end());
    // Settle the market quarter first, then spread towards the town walls.
    std::stable_sort(frontages.begin(), frontages.end(), [&](const auto& a, const auto& b) {
        auto quarter = [&](Position p) {
            const double dx = (p.x - cx) / rx, dy = (p.y - cy) / ry;
            return static_cast<int>(std::sqrt(dx * dx + dy * dy) * 3);
        };
        return quarter(a.road) < quarter(b.road);
    });
    // Back plots follow the street-facing houses. Their clearance becomes
    // paved access at the end, so a plot need not touch an original road.
    const auto street_frontages = frontages.size();
    for (std::size_t y = 1; y + 1 < height; ++y) {
        for (std::size_t x = 1; x + 1 < width; ++x) {
            add_frontages(x, y, true);
        }
    }
    Shuffle(frontages.begin() + street_frontages, frontages.end());
    std::vector<SBuilding> buildings;
    // Fill street frontages first, then the remaining plots. Every house
    // keeps a one-cell perimeter passage shared with its neighbours.
    for (std::size_t index = 0; index < frontages.size() && buildings.size() < number_of_buildings; ++index) {
        const auto frontage = frontages[index];
        const auto access_type = map.get(frontage.road).getType();
        if (access_type != "corridor" && access_type != "grass") {
            continue;
        }
        const bool back_plot = index >= street_frontages;
        for (int attempt = 0; attempt < (back_plot ? 9 : 5); ++attempt) {
            // Compact cottages dominate. Small workshops and sheds fill
            // narrow back plots that cannot accommodate a five-tile house.
            int w = 4, h = 4;
            if (attempt < 3) {
                w = 2 * (2 + (Random(4) == 0 ? 1 : 0));
                h = 2 * (2 + (Random(4) == 0 ? 1 : 0));
            } else if (attempt >= 7) {
                w = h = 2;
            } else if (attempt == 5) {
                w = 2;
            } else if (attempt == 6) {
                h = 2;
            }
            // A generated home needs room for its hearth, a bed, and one
            // clear tile. Buildings with a single interior cell cannot be
            // furnished as homes and should not be stamped into the town.
            if ((w - 1) * (h - 1) < 3 || static_cast<std::size_t>(std::min(w, h) - 1) < narrowest_room) {
                continue;
            }
            const int frontage_length = frontage.dx == 0 ? w : h;
            const int offset = attempt < 3 ? 1 + 2 * Random(frontage_length / 2) :
                               1 + 2 * ((attempt - 3) % (frontage_length / 2));
            const int door_x = static_cast<int>(frontage.road.x) + frontage.dx;
            const int door_y = static_cast<int>(frontage.road.y) + frontage.dy;
            const int left = frontage.dx == 0 ? door_x - offset : door_x - (frontage.dx < 0 ? w : 0);
            const int top = frontage.dy == 0 ? door_y - offset : door_y - (frontage.dy < 0 ? h : 0);
            if (left < 1 || top < 1 || left + w + 1 >= static_cast<int>(width) || top + h + 1 >= static_cast<int>(height)) {
                continue;
            }
            bool fits = true;
            for (int y = top - 1; y <= top + h + 1 && fits; ++y) {
                for (int x = left - 1; x <= left + w + 1; ++x) {
                    const auto type = map.get(x, y).getType();
                    const bool footprint = x >= left && x <= left + w && y >= top && y <= top + h;
                    const bool occupied = footprint ? main_road[y * width + x] || (type != "grass" && type != "corridor") :
                                          type == "wall" || type == "door_closed" || type == "room";
                    if (!inside[y * width + x] || occupied) {
                        fits = false;
                        break;
                    }
                }
            }
            if (!fits) {
                continue;
            }
            SBuilding building;
            building.corner1 = Position(left, top);
            building.corner2 = Position(left + w, top + h);
            building.door = Position(door_x, door_y);
            for (int y = top; y <= top + h; ++y) {
                for (int x = left; x <= left + w; ++x) {
                    map.SetCell(x, y, "wall");
                }
            }
            CreateBuildingInterior(map, building);
            // Adjacent houses share this clearance, leaving exactly one tile
            // between walls. The loop is linked to the entrance's street.
            for (int y = top - 1; y <= top + h + 1; ++y) {
                for (int x = left - 1; x <= left + w + 1; ++x) {
                    if (x == left - 1 || x == left + w + 1 || y == top - 1 || y == top + h + 1) {
                        if (map.get(x, y).getType() == "grass") {
                            map.SetCell(x, y, "corridor");
                        }
                    }
                }
            }
            buildings.push_back(building);
            break;
        }
    }
    // Paved courtyards and residual passages replace all urban grass.
    // Outside the ramparts the countryside remains green.
    std::vector<bool> vacant(width * height);
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            if (inside[y * width + x] && map.get(x, y).getType() == "grass") {
                vacant[y * width + x] = true;
                map.SetCell(x, y, "corridor");
            }
        }
    }
    // A handful of tiny two-tile gardens sit in leftover pockets against
    // house walls. They never replace the main streets or an entrance path.
    std::vector<Position> gardens;
    for (std::size_t y = 1; y + 1 < height; ++y) {
        for (std::size_t x = 1; x + 2 < width; ++x) {
            if (!vacant[y * width + x] || !vacant[y * width + x + 1]) {
                continue;
            }
            const bool beside_house = std::ranges::any_of(buildings, [&](const auto& b) {
                return x > b.corner1.x && x + 1 < b.corner2.x &&
                       (y + 2 == b.corner1.y || y == b.corner2.y + 2);
            });
            if (beside_house) {
                gardens.emplace_back(x, y);
            }
        }
    }
    Shuffle(gardens.begin(), gardens.end());
    std::vector<Position> planted;
    for (const auto garden : gardens) {
        if (planted.size() >= buildings.size() / 10) {
            break;
        }
        if (std::ranges::any_of(planted, [&](Position p) {
                return std::abs(static_cast<int>(p.x) - static_cast<int>(garden.x)) <= 3 &&
                       std::abs(static_cast<int>(p.y) - static_cast<int>(garden.y)) <= 2;
            })) {
            continue;
        }
        map.SetCell(garden, "plant");
        map.SetCell(garden.x + 1, garden.y, "plant");
        planted.push_back(garden);
    }
    // Find the largest paved square in each quarter. A maximal-square
    // scan excludes the main roads, gardens and buildings, so narrow lanes
    // and the wide gate roads do not masquerade as public squares.
    struct Square { int side = 0; Position centre; double offset = 0; };
    std::array<Square, 4> squares;
    std::vector<int> side(width * height);
    auto quarter = [&](std::size_t x, std::size_t y) {
        return (y >= height / 2 ? 2 : 0) + (x >= width / 2 ? 1 : 0);
    };
    for (std::size_t y = 1; y < height; ++y) {
        for (std::size_t x = 1; x < width; ++x) {
            const auto cell = y * width + x;
            if (!inside[cell] || main_road[cell] || map.get(x, y).getType() != "corridor") {
                continue;
            }
            const int q = quarter(x, y);
            const int left = quarter(x - 1, y) == q ? side[cell - 1] : 0;
            const int above = quarter(x, y - 1) == q ? side[cell - width] : 0;
            const int diagonal = quarter(x - 1, y - 1) == q ? side[cell - width - 1] : 0;
            const int size = side[cell] = 1 + std::min({left, above, diagonal});
            if (size < 3) {
                continue;
            }
            const Position centre(x - size / 2, y - size / 2);
            const double dx = centre.x - (q % 2 == 0 ? width * 0.25 : width * 0.75);
            const double dy = centre.y - (q < 2 ? height * 0.25 : height * 0.75);
            const double offset = dx * dx + dy * dy;
            if (size > squares[q].side || (size == squares[q].side && offset < squares[q].offset)) {
                squares[q] = {size, centre, offset};
            }
        }
    }
    for (const auto& square : squares) {
        if (square.side >= 3) {
            map.SetCell(square.centre, "well");
        }
    }
    // Export the actual openings at the ramparts, rather than the temporary
    // edge waypoints used to draw the roads. Leave no road stubs outside.
    for (const auto edge : gates) {
        Position opening;
        std::size_t nearest = std::numeric_limits<std::size_t>::max();
        for (std::size_t y = 1; y + 1 < height; ++y) {
            for (std::size_t x = 1; x + 1 < width; ++x) {
                if (!inside[y * width + x] || map.get(x, y).getType() != "corridor") {
                    continue;
                }
                if (inside[y * width + x - 1] && inside[y * width + x + 1] &&
                        inside[(y - 1) * width + x] && inside[(y + 1) * width + x]) {
                    continue;
                }
                const auto distance = Position(x, y).Distance(edge);
                if (distance < nearest) {
                    nearest = distance;
                    opening = Position(x, y);
                }
            }
        }
        if (town_gates && opening.x != Position::invalid) {
            town_gates->push_back(opening);
        }
    }
    CMatrix<bool> outside_mask(width, height, false);
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            if (!inside[y * width + x]) {
                outside_mask.set(x, y, true);
            }
        }
    }
    FillBiome(map, outside_mask, surrounding_biome);
    return buildings;
}

/**
 * @brief Fills a map with a walled market town surrounded by grass.
 * @param[in,out] map Destination map, overwritten by the generator. Nonempty maps
 *                    with either dimension below 19 receive simple crossing paths.
 * @param number_of_buildings Maximum number of buildings to place.
 * @param[out] town_gates Optional vector, cleared before use and filled with map-local
 *                        corridor positions at the rampart openings.
 * @param narrowest_room The narrowest a building may be inside, in cells (see above).
 * @return Buildings with inclusive wall corners and street-facing doors.
 */
export inline std::vector<SBuilding> CreateGrowthTown(CMap& map, std::size_t number_of_buildings = 80,
                                                     std::vector<Position>* town_gates = nullptr,
                                                     std::size_t narrowest_room = 1)
{
    return CreateGrowthTown(map, SSolidBiome{"grass"}, number_of_buildings, town_gates, narrowest_room);
}
} // namespace RL
