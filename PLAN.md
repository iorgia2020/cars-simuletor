# Plan of the game (state of 26 December 2026)

Own C++20 engine, DirectX 12, standalone `GreeceCarSimulator.exe`. Rules: nothing is shown as finished that is not, no empty buttons.

| Wish | State |
|---|---|
| Window, camera, terrain, road, light, driving physics, one real car (BMW M4 Competition 2022) | done |
| Menu, instruments, settings, saved progress, keyboard / gamepad / steering wheel | done, devices to be tested |
| Sound: every engine has its own voice (number of cylinders, size, diesel, turbo, supercharger), cold start, blow-off, pops, turbochargers, tyres, wind, horn, steps, doors, pump, tools, nature of Greece, the four nearest other cars with Doppler | done; checked by measuring only: nobody has listened to it on a real computer yet |
| Roadside: walls, buildings, guard rails, trees, lamps, signs | done, faults left |
| Rain, spray, tyre smoke, wipers | done |
| All of Greece from OpenStreetMap | done; every road (2,625,539 roads, 466,016 km) was checked again on 26 December (fourth full run): no step or gap at any joint; left: 8,983 roads with a rough place (18,474 before), 5,226 with a rail, parapet or wall inside of the edge, 1,433 bridges and tunnels where the ground comes in a little, 895 low bridges, 1,025 roads touched by a house, 386 narrow roads with a gap in the surface (2,071 before), 11 places where two squares of the map differ by 3 to 18 cm |
| 17 real cars with their own engine, gearbox, weight and driven wheels | done; numbers from memory of data sheets; the BMW M4 and the BMW M3 (E46, 990,000 triangles, three levels of detail) have working instruments and doors, hood and boot that open; the other 15 have simpler models whose doors do not open |
| Economy, garage, jobs, races against 1 or 2 drivers, time trials, daily challenges, fuel, repairs, selling | done |
| Places in the world: car dealers and workshops that can be entered, petrol stations with nozzle and hose or attendant | done; not in the main menu any more |
| On foot: getting out and in, walking, running, menu with Y, repairs beside the road | done; gamepad not tested |
| Athens to Thessaloniki in ten minutes | done: long ways are driven in parts at real speed, 7.1 minutes of driving in the test; can be switched off |
| Navigation along the roads, traffic | done; toll bars missing |
| Damage | done: dents, broken lamps and glass, bent wheels, steam, on all cars; bumpers and mirrors come off only on the M4; the cars of others are not dented |
| Customisation with live preview: 24 places, engine swaps, forced induction, own ECU programmes | done for the M4 and the M3; the other cars: paint and performance parts |
| Picture in 4K: always drawn with 3840 x 2160 points when the player wants it, blades of grass up to 72 m, light thrown from surface to surface, eye that adapts to dark streets, real mirrors in both BMWs | done; speed on a real graphics card not measured |
| Finer physics: heat, pressure and wear of every tyre, side wind, slipstream, weight of the fuel; screen with all forces (F2) | done, 50 checks |
| Playing with other people: rooms in the game (same network by itself, internet with a code and UPnP), own server program, up to 32 players, names, messages, map, races, one clock and weather | done; checked on one computer with a bad line (15 % of the packets lost), not yet between two homes. There is no room that is always open until somebody runs `server/` |
| Computer cars | very few alone (a sixth of before), none online; races against one or two instead of three or five |
| New main menu, map of all Greece, collection | done |
| Final quality control | at the end of every version |
