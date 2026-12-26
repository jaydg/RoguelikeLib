import rl.mapgenerators.riverland;
import rl.mapgenerators.caveandglade;
import rl.mapgenerators.biomes;
import rl.mapgenerators.growthtown;
import rl.mapgenerators.simplecity;
import rl.mapgenerators.multiregion;
import rl.randomness;
import rltests.check;
import std;

using RL::tests::Check;

void TestForestRoads()
{
    std::size_t centres = 0, paved_centres = 0, base_roads = 0, extra_roads = 0, trail_cells = 0;
    for (unsigned seed = 0; seed < 24; ++seed) {
        const RL::Size size(seed % 2 ? 120 : 79, seed % 2 ? 80 : 50);
        RL::CMap map(size), base(size), replay(size);
        RL::InitRandomness(seed);
        const auto locations = RL::GenerateForest(map, 0.7f, 0.05f, 5, 8, 1, 3);
        RL::InitRandomness(seed);
        RL::GenerateForest(base, 0.7f, 0.05f, 5, 0, 1, 3);
        RL::InitRandomness(seed);
        RL::GenerateForest(replay, 0.7f, 0.05f, 5, 8, 1, 3);
        std::vector<bool> seen(size.x * size.y);
        std::vector<RL::Position> queue{locations.front().center};
        seen[queue.front().y * size.x + queue.front().x] = true;
        for (std::size_t i = 0; i < queue.size(); ++i) {
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const RL::Position next(queue[i].x + dx, queue[i].y + dy);
                    if (!map.inside(next) || !map.get(next).isPassable()) continue;
                    const auto cell = next.y * size.x + next.x;
                    if (!seen[cell]) { seen[cell] = true; queue.push_back(next); }
                }
            }
        }
        bool connected = true, reproducible = true;
        for (const auto& clearing : locations) {
            connected &= seen[clearing.center.y * size.x + clearing.center.x] && map.get(clearing.center).isPassable();
            ++centres;
            paved_centres += map.get(clearing.center).getType() == "corridor";
        }
        for (std::size_t y = 0; y < size.y; ++y) {
            for (std::size_t x = 0; x < size.x; ++x) {
                reproducible &= map.get(x, y).getType() == replay.get(x, y).getType();
                base_roads += base.get(x, y).getType() == "corridor" || base.get(x, y).getType() == "bridge";
                extra_roads += map.get(x, y).getType() == "corridor" || map.get(x, y).getType() == "bridge";
                trail_cells += map.get(x, y).getType() == "trail";
            }
        }
        Check(connected, "clearing entrances stay reachable, including rivers and scattered rocks");
        Check(reproducible, "forest road networks reproduce from their seed");

        // Verify bridges run strictly straight and connect solid land on both banks (.===.)
        bool bridges_valid = true;
        for (std::size_t y = 0; y < size.y; ++y) {
            for (std::size_t x = 0; x < size.x; ++x) {
                if (map.get(x, y).getType() != "bridge") continue;
                bool part_of_straight_bridge = false;
                const int dirs[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
                for (const auto& [dx, dy] : dirs) {
                    int fx = static_cast<int>(x), fy = static_cast<int>(y);
                    while (map.inside(fx, fy) && map.get(fx, fy).getType() == "bridge") {
                        fx += dx; fy += dy;
                    }
                    int bx = static_cast<int>(x), by = static_cast<int>(y);
                    while (map.inside(bx, by) && map.get(bx, by).getType() == "bridge") {
                        bx -= dx; by -= dy;
                    }
                    if (map.inside(fx, fy) && map.inside(bx, by) &&
                        map.get(fx, fy).getType() != "water" &&
                        map.get(bx, by).getType() != "water") {
                        part_of_straight_bridge = true;
                        break;
                    }
                }
                bridges_valid &= part_of_straight_bridge;
            }
        }
        Check(bridges_valid, "all bridges run strictly straight and connect solid land on both banks");
    }
    Check(paved_centres * 10 < centres, "forest roads leave clearing centres predominantly unpaved");
    Check(extra_roads < base_roads * 2, "additional routes share substantial portions of the existing road network");
    Check(trail_cells > 0, "forest clearings contain visible worn trail pathways connecting entrances");
}

void TestBiomes()
{
    // 1. Masked Solid fill
    {
        RL::CMap map(RL::Size(20, 20));
        map.Clear("grass");
        RL::CMatrix<bool> mask(map.getSize(), false);
        for (std::size_t y = 5; y < 15; ++y) {
            for (std::size_t x = 5; x < 15; ++x) {
                mask.set(x, y, true);
            }
        }
        RL::FillSolid(map, mask, RL::SSolidBiome{"wall"});
        bool solid_intact = true, outside_intact = true;
        for (std::size_t y = 0; y < 20; ++y) {
            for (std::size_t x = 0; x < 20; ++x) {
                if (x >= 5 && x < 15 && y >= 5 && y < 15) {
                    solid_intact &= map.get(x, y).getType() == "wall";
                } else {
                    outside_intact &= map.get(x, y).getType() == "grass";
                }
            }
        }
        Check(solid_intact && outside_intact, "FillSolid populates only masked area and preserves surroundings");
    }

    // 2. Masked Forest fill
    {
        RL::CMap map(RL::Size(40, 40));
        map.Clear("room");
        RL::CMatrix<bool> mask(map.getSize(), false);
        for (std::size_t y = 10; y < 30; ++y) {
            for (std::size_t x = 10; x < 30; ++x) {
                mask.set(x, y, true);
            }
        }
        RL::FillForest(map, mask, RL::SForestBiome{
            .tree_density = 0.8f,
            .rock_density = 0.1f,
            .vegetation_density = 0.7f
        }, 12345);
        bool outside_preserved = true;
        std::size_t trees = 0, plants = 0, rocks = 0, grass = 0;
        for (std::size_t y = 0; y < 40; ++y) {
            for (std::size_t x = 0; x < 40; ++x) {
                if (x >= 10 && x < 30 && y >= 10 && y < 30) {
                    const auto type = map.get(x, y).getType();
                    trees += type == "tree";
                    plants += type == "plant";
                    rocks += type == "rock";
                    grass += type == "grass";
                } else {
                    outside_preserved &= map.get(x, y).getType() == "room";
                }
            }
        }
        Check(outside_preserved, "FillForest preserves unmasked surroundings");
        Check(trees > 0 && plants > 0 && rocks > 0 && grass > 0, "FillForest produces trees, plants, rocks, and grass");
        Check(trees > plants, "FillForest respects tree_density ratio");
    }

    // 2b. A sparse forest - little vegetation, few of it trees, as around a
    // town - still has its share of trees: the noise that chooses tree or
    // plant must not follow the noise that chose vegetation
    {
        RL::CMap map(RL::Size(280, 120));
        RL::CMatrix<bool> mask(map.getSize(), true);
        RL::FillForest(map, mask, RL::SForestBiome{
            .tree_density = 0.08f,
            .rock_density = 0.005f,
            .vegetation_density = 0.15f
        }, 328352183);
        std::size_t trees = 0, plants = 0;
        for (std::size_t y = 0; y < map.getHeight(); ++y) {
            for (std::size_t x = 0; x < map.getWidth(); ++x) {
                trees += map.get(x, y).getType() == "tree";
                plants += map.get(x, y).getType() == "plant";
            }
        }
        const double share = static_cast<double>(trees) / static_cast<double>(trees + plants);
        Check(share > 0.06 && share < 0.10, "a sparse forest has about its tree_density's share of trees among its vegetation");
    }

    // 3. Masked Bog fill
    {
        RL::CMap map(RL::Size(40, 40));
        map.Clear("grass");
        RL::CMatrix<bool> mask(map.getSize(), true);
        RL::FillBog(map, mask, RL::SBogBiome{}, 54321);
        std::size_t pools = 0, reeds = 0, ground = 0;
        for (std::size_t y = 0; y < 40; ++y) {
            for (std::size_t x = 0; x < 40; ++x) {
                const auto type = map.get(x, y).getType();
                pools += type == "bog_pool";
                reeds += type == "bog_reeds";
                ground += type == "bog_ground";
            }
        }
        Check(pools > 0 && reeds > 0 && ground > 0, "FillBog generates pools, reeds, and bog ground");
    }

    // 4. FillBiome variant dispatch
    {
        RL::CMap map(RL::Size(30, 30));
        map.Clear("grass");
        RL::CMatrix<bool> mask(map.getSize(), true);
        RL::FillBiome(map, mask, RL::SBogBiome{}, nullptr, nullptr, 999);
        std::size_t bog_count = 0;
        for (std::size_t y = 0; y < 30; ++y) {
            for (std::size_t x = 0; x < 30; ++x) {
                const auto type = map.get(x, y).getType();
                bog_count += type == "bog_pool" || type == "bog_reeds" || type == "bog_ground";
            }
        }
        Check(bog_count == 30 * 30, "FillBiome variant dispatcher correctly delegates to FillBog");
    }

    // Fallen logs lie by themselves: none runs on into another
    {
        RL::CMap map(RL::Size(200, 100));
        map.Clear("grass");
        RL::CMatrix<bool> mask(map.getSize(), true);
        const auto is_log = [&](std::size_t x, std::size_t y) {
            const auto type = map.get(x, y).getType();
            return type == "fallen_log" || type == "fallen_log_vertical";
        };
        std::size_t logs = 0, largest = 0;
        for (unsigned seed = 0; seed < 8; ++seed) {
            RL::FillHills(map, mask, {}, nullptr, nullptr, seed);
            std::vector<bool> seen(200 * 100);
            for (std::size_t y = 0; y < 100; ++y) {
                for (std::size_t x = 0; x < 200; ++x) {
                    if (seen[y * 200 + x] || !is_log(x, y)) continue;
                    std::vector<RL::Position> run{RL::Position(x, y)};
                    seen[y * 200 + x] = true;
                    for (std::size_t i = 0; i < run.size(); ++i) {
                        for (int dy = -1; dy <= 1; ++dy) {
                            for (int dx = -1; dx <= 1; ++dx) {
                                const RL::Position next(run[i].x + dx, run[i].y + dy);
                                if (!map.inside(next) || seen[next.y * 200 + next.x] || !is_log(next.x, next.y)) continue;
                                seen[next.y * 200 + next.x] = true;
                                run.push_back(next);
                            }
                        }
                    }
                    ++logs;
                    largest = std::max(largest, run.size());
                }
            }
        }
        Check(logs > 0 && largest <= 3, "FillHills lays single fallen logs, apart from one another");
    }

    // 5. CreateCaveAndGlade with TerrainBiome
    {
        RL::CMap map(RL::Size(40, 40));
        RL::CreateCaveAndGlade(map, RL::SForestBiome{.vegetation_density = 0.8f}, RL::SGrasslandBiome{}, RL::GladeShape, RL::GladeWater);
        bool has_forest_trees = false, has_grass = false;
        for (std::size_t y = 0; y < 40; ++y) {
            for (std::size_t x = 0; x < 40; ++x) {
                const auto type = map.get(x, y).getType();
                has_forest_trees |= type == "tree";
                has_grass |= type == "grass";
            }
        }
        Check(has_forest_trees && has_grass, "CreateCaveAndGlade with TerrainBiome fills walls with forest and glades with grassland");
    }

    // 6. CreateRiverland with Bog biome
    {
        RL::CMap map(RL::Size(79, 50));
        RL::InitRandomness(42);
        const auto locations = RL::CreateRiverland(map, RL::SBogBiome{}, 4, 6, 1, 4);
        Check(!locations.empty(), "CreateRiverland with SBogBiome succeeds and creates clearings");
        bool saw_bog_pool = false, saw_water = false, saw_bridge_or_road = false;
        for (std::size_t y = 0; y < map.getHeight(); ++y) {
            for (std::size_t x = 0; x < map.getWidth(); ++x) {
                const auto type = map.get(x, y).getType();
                saw_bog_pool |= type == "bog_pool";
                saw_water |= type == "water";
                saw_bridge_or_road |= type == "bridge" || type == "corridor";
            }
        }
        Check(saw_bog_pool && saw_water && saw_bridge_or_road, "CreateRiverland with SBogBiome generates rivers, bridges, and bog terrain");

        // Verify GenerateForest alias produces equivalent locations
        RL::CMap alias_map(RL::Size(79, 50));
        RL::InitRandomness(42);
        const auto alias_locs = RL::GenerateForest(alias_map, RL::SBogBiome{}, 4, 6, 1, 4);
        Check(alias_locs.size() == locations.size(), "GenerateForest alias returns identical clearing count");
    }

    // 7. CreateGrowthTown with SForestBiome surrounding countryside
    {
        RL::CMap map(RL::Size(80, 80));
        RL::InitRandomness(123);
        const auto buildings = RL::CreateGrowthTown(map, RL::SForestBiome{.vegetation_density = 0.9f}, 30);
        bool has_forest_outside = false;
        bool has_town_wall = false;
        for (std::size_t y = 0; y < 10; ++y) {
            for (std::size_t x = 0; x < 10; ++x) {
                const auto type = map.get(x, y).getType();
                has_forest_outside |= type == "tree" || type == "plant" || type == "rock";
            }
        }
        for (std::size_t y = 0; y < map.getHeight(); ++y) {
            for (std::size_t x = 0; x < map.getWidth(); ++x) {
                has_town_wall |= map.get(x, y).getType() == "wall";
            }
        }
        Check(!buildings.empty() && has_town_wall && has_forest_outside,
              "CreateGrowthTown with SForestBiome surrounds the walled town with forest terrain");
    }

    // 8. CreateSimpleCity with SBogBiome on open grounds
    {
        RL::CMap map(RL::Size(60, 60));
        RL::InitRandomness(456);
        RL::CreateSimpleCity(map, 8, RL::SBogBiome{});
        bool has_walls = false, has_bog = false;
        for (std::size_t y = 0; y < map.getHeight(); ++y) {
            for (std::size_t x = 0; x < map.getWidth(); ++x) {
                const auto type = map.get(x, y).getType();
                has_walls |= type == "wall";
                has_bog |= type == "bog_pool" || type == "bog_reeds" || type == "bog_ground";
            }
        }
        Check(has_walls && has_bog, "CreateSimpleCity with SBogBiome places buildings on a bog terrain");
    }

    // 9. CreateMultiRegion with custom SMultiRegionConfig
    {
        RL::CMap map(RL::Size(100, 60));
        RL::InitRandomness(789);
        RL::SMultiRegionConfig config{
            .num_regions = 15,
            .with_buildings = true,
            .forest_biome = RL::SBogBiome{}, // override forest with bog
        };
        const auto info = RL::CreateMultiRegion(map, config);
        Check(info.regions == 15, "CreateMultiRegion with SMultiRegionConfig creates requested regions");
        bool has_bog = false;
        for (std::size_t y = 0; y < map.getHeight(); ++y) {
            for (std::size_t x = 0; x < map.getWidth(); ++x) {
                const auto type = map.get(x, y).getType();
                has_bog |= type == "bog_pool" || type == "bog_reeds" || type == "bog_ground";
            }
        }
        Check(has_bog, "CreateMultiRegion with overridden forest_biome places bog terrain");

        // Verify CreateVoronoiWilderness alias
        RL::CMap alias_map(RL::Size(100, 60));
        RL::InitRandomness(789);
        const auto alias_info = RL::CreateVoronoiWilderness(alias_map, config);
        Check(alias_info.regions == 15, "CreateVoronoiWilderness alias returns identical region count");
    }
}

void TestRiverCourse()
{
    const RL::Size size(120, 80);

    for (unsigned seed = 0; seed < 8; ++seed) {
        RL::CMap map(size);
        RL::InitRandomness(seed);
        const std::array courses{RL::SRiverCourse{RL::Position(30, 0), RL::Position(80, 79), 2.5, 3.0}};
        RL::CreateRiverland(map, 0.3f, 0.02f, 3, 4, 1, 0, 0.3f, false, courses);
        Check(map.get(30, 0).getType() == "water" && map.get(80, 79).getType() == "water", "a river runs from the start of its course to its end");
        std::size_t narrowest = size.x;

        for (std::size_t y = 0; y < size.y; ++y) {
            std::size_t across = 0;

            for (std::size_t x = 0; x < size.x; ++x) {
                across += map.get(x, y).getType() == "water" ? 1 : 0;
            }

            narrowest = std::min(narrowest, across);
        }

        Check(narrowest >= 3, "a river as wide as its course asks is nowhere a stream");
    }
}
