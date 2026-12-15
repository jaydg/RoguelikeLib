module;

export module rl.mapgenerators.mines;

import rl.distance;
import rl.map;
import rl.maputils;
import rl.position;
import rl.randomness;
import std;

export namespace RL
{

/**
 * @brief Digs a tunnel from one point towards another, as a random walk that
 * never steps away from its goal: each step goes along x or along y, the more
 * likely the further there is to go that way.
 *
 * The tunnel winds a little where a straight line would not, and is dug one
 * cell after another, each beside the one before, across corners too. The
 * point it starts from is not dug: it is where the tunnel leaves from.
 *
 * @param level the map to dig in
 * @param from where the tunnel starts
 * @param to where it leads
 * @param tile the type of tile it is dug as
 * @param stop called with each cell before it is dug: true ends the tunnel
 *        there, undug; if empty, it goes all the way
 */
void DigTunnel(CMap &level, Position from, const Position& to, std::string_view tile = "corridor",
               const std::function<bool(const Position&)>& stop = {})
{
    std::size_t diff_x = diff(from.x, to.x);
    std::size_t diff_y = diff(from.y, to.y);

    while (!(diff_x == 0 && diff_y == 0)) {
        // move horizontally
        if (RandomLowerThatLimit(diff_x, diff_x + diff_y)) {
            diff_x--;

            if (from.x > to.x) {
                from.x--;
            } else {
                from.x++;
            }
        } else {
            diff_y--;

            if (from.y > to.y) {
                from.y--;
            } else {
                from.y++;
            }
        }

        if (stop && stop(from)) {
            break;
        }

        level.SetCell(from.x, from.y, tile);
    }
}

void CreateMines(CMap &level, int max_number_of_rooms = 10)
{
    if (level.getWidth() == 0 || level.getHeight() == 0) {
        return;
    }

    level.Clear();

    typedef std::list <SRoom> list_of_rooms;

    list_of_rooms :: iterator m;
    list_of_rooms rooms;
    SRoom room;

    Position p, p1, p2;

    // Place rooms
    for (int room_number = 0; room_number < max_number_of_rooms; ++room_number) {
        // size of room
        const std::size_t sx = Random(5) + 6;
        const std::size_t sy = Random(5) + 6;

        if (FindOnMapRandomRectangleOfType(level, "wall", p, Size(sx + 4, sy + 4))) {
            p.x += 2;
            p.y += 2;

            // Connect the room to existing one
            if (!rooms.empty()) {
                std::size_t random_number = Random(rooms.size());

                for (m = rooms.begin(); ; ++m) {
                    if (random_number == 0) {
                        break;
                    }

                    random_number--;
                }

                // center of this room
                p1.x = p.x + sx / 2;
                p1.y = p.y + sy / 2;

                // center of second room
                p2.x = m->corner1.x + (m->corner2.x - m->corner1.x) / 2;
                p2.y = m->corner1.y + (m->corner2.y - m->corner1.y) / 2;

                // the tunnel ends where it comes into a room, or, as likely
                // as not, where it meets another tunnel
                DigTunnel(level, p1, p2, "corridor", [&level](const Position & at) {
                    return level.get(at).getType() == "room" || (level.get(at).getType() == "corridor" && CoinToss());
                });
            }

            // add to list of rooms
            room.corner1.x = p.x;
            room.corner1.y = p.y;
            room.corner2.x = p.x + sx;
            room.corner2.y = p.y + sy;
            room.type = room_number;
            rooms.push_back(room);

            // draw_room
            int room_type = static_cast<int>(Random(4));

            if (sx == sy) {
                room_type = 3;
            }

            if (room_type != 2) {
                for (std::size_t y = 0; y < sy; y++)
                    for (std::size_t x = 0; x < sx; x++) {
                        switch (room_type) {
                        case 0: // rectangle room
                        case 1:
                            level.SetCell(p.x + x, p.y + y, "room");
                            break;

                        case 3: // round room
                        default:
                            if (Distance(sx / 2, sx / 2, x, y) < sx / 2) {
                                level.SetCell(p.x + x, p.y + y, "room");
                            }

                            break;
                        }
                    }
            } // end if
            else { // typ==2 - Diamond
                for (std::size_t y = 0; y <= sy / 2; y++)
                    for (std::size_t x = 0; x <= sx / 2; x++) {
                        if (y >= x) {
                            level.SetCell(p.x + x + sx / 2, p.y + y, "room");
                            level.SetCell(p.x + x + sx / 2, p.y + sy - y, "room");
                            level.SetCell(p.x + sx / 2 - x, p.y + y, "room");
                            level.SetCell(p.x + sx / 2 - x, p.y + sy - y, "room");
                        }
                    }
            }
        } // end of room addition
    }
}

} // end of namespace RL
