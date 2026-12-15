// Digging a mine's workings: a tunnel walked towards its goal

import rl.distance;
import rl.map;
import rl.tile;
import rl.position;
import rl.randomness;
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
