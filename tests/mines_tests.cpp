// Digging a mine's workings: a tunnel walked towards its goal, and the
// delve started where a tunnel ends and kept within what may be dug

import rl.distance;
import rl.map;
import rl.tile;
import rl.position;
import rl.randomness;
import rl.mapgenerators.delve;
import rl.mapgenerators.mines;
import rltests.check;
import std;

using RL::tests::Check;

namespace
{

// The cells of a type on a map
std::size_t Count(const RL::CMap& map, std::string_view type)
{
    return static_cast<std::size_t>(std::ranges::count_if(map.data_span(), [&](const RL::CTile& tile) {
        return tile.getType() == type;
    }));
}

} // namespace

void TestDigTunnel()
{
    bool reaches = true, steps = true, never_back = true, starts_open = true;

    for (unsigned seed = 0; seed < 20; ++seed) {
        RL::InitRandomness(seed);
        RL::CMap map(RL::Size(60, 30));
        map.Clear("wall");
        const RL::Position from(3 + seed % 7, 4 + seed % 5), to(50 - seed % 9, 25 - seed % 6);
        RL::DigTunnel(map, from, to);
        reaches &= map.get(to).getType() == "corridor";
        starts_open &= map.get(from).getType() == "wall";
        // as many cells as steps along x and y, no more: it never turns back
        never_back &= Count(map, "corridor") == RL::diff(from.x, to.x) + RL::diff(from.y, to.y);

        // each cell dug beside another, from the start on
        for (std::size_t y = 0; y < map.getHeight(); ++y) {
            for (std::size_t x = 0; x < map.getWidth(); ++x) {
                if (map.get(x, y).getType() != "corridor") {
                    continue;
                }

                bool beside = RL::Position(x, y).ChebyshevDistance(from) == 1;

                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const RL::Position next(x + dx, y + dy);
                        beside |= (dx || dy) && map.inside(next) && map.get(next).getType() == "corridor";
                    }
                }

                steps &= beside;
            }
        }
    }

    Check(reaches && starts_open, "a tunnel reaches its goal, and leaves its start as it was");
    Check(never_back && steps, "a tunnel steps towards its goal only, one cell beside the next");

    // Stopped where it comes upon something
    RL::InitRandomness(1);
    RL::CMap map(RL::Size(40, 10));
    map.Clear("wall");

    for (std::size_t y = 0; y < 10; ++y) {
        map.SetCell(20, y, "room");
    }

    RL::DigTunnel(map, RL::Position(2, 5), RL::Position(35, 5), "corridor", [&map](const RL::Position& at) {
        return map.get(at).getType() == "room";
    });
    bool beyond = false;

    for (std::size_t y = 0; y < 10; ++y) {
        for (std::size_t x = 21; x < 40; ++x) {
            beyond |= map.get(x, y).getType() == "corridor";
        }
    }

    Check(Count(map, "corridor") > 0 && !beyond && Count(map, "room") == 10, "a tunnel told to stop ends there, undug");
}

void TestDelveFrom()
{
    // Kept within a band of the map, from the end of a tunnel leading to it
    bool kept = true, from_tunnel = true, counted = true, enough = true;

    for (unsigned seed = 0; seed < 20; ++seed) {
        RL::InitRandomness(seed);
        RL::CMap map(RL::Size(80, 40));
        map.Clear("wall");
        const auto in_band = [](const RL::Position& at) {
            return at.y >= 15 && at.y < 25;
        };
        RL::DigTunnel(map, RL::Position(40, 2), RL::Position(40, 15));
        const auto before = Count(map, "corridor");
        const int dug = RL::DelveFrom(map, RL::Position(40, 15), seed % 2 ? "old35_0" : "old12_0", 200, in_band);
        counted &= Count(map, "corridor") == before + static_cast<std::size_t>(dug);
        enough &= dug >= 100;

        for (std::size_t y = 0; y < map.getHeight(); ++y) {
            for (std::size_t x = 0; x < map.getWidth(); ++x) {
                kept &= map.get(x, y).getType() != "corridor" || in_band(RL::Position(x, y)) || (x == 40 && y < 15);
            }
        }

        // all of it reached from the tunnel's end
        std::vector<RL::Position> queue{RL::Position(40, 15)};
        std::set<std::pair<std::size_t, std::size_t>> seen{{40, 15}};

        for (std::size_t i = 0; i < queue.size(); ++i) {
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const RL::Position next(queue[i].x + dx, queue[i].y + dy);

                    if (map.inside(next) && map.get(next).isPassable() && seen.emplace(next.x, next.y).second) {
                        queue.push_back(next);
                    }
                }
            }
        }

        from_tunnel &= seen.size() == Count(map, "corridor");
    }

    Check(kept && counted, "the delve digs only where it may, and tells how much it dug");
    Check(enough && from_tunnel, "delved on from the end of a tunnel, all of it is reached from there");

    // A table there is no preset of digs nothing
    RL::CMap map(RL::Size(20, 20));
    map.Clear("wall");
    Check(RL::DelveFrom(map, RL::Position(10, 10), "no such table", 50) == 0 && Count(map, "corridor") == 0,
          "a delve by a table there is none of digs nothing");
}
