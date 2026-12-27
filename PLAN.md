# Plan of the game (state of 27 December 2026)

Own C++20 engine, DirectX 12, standalone `GreeceCarSimulator.exe`. Rules: nothing is shown as finished that is not, no empty buttons.

| Wish | State |
|---|---|
| Window, camera, terrain, road, light, driving physics, one real car (BMW M4 Competition 2022) | done |
| Menu, instruments, settings, saved progress, keyboard / gamepad / steering wheel | done, devices to be tested |
| Sound: every engine has its own voice (number of cylinders, size, diesel, turbo, supercharger), cold start, blow-off, pops, turbochargers, tyres, wind, horn, steps, doors, pump, tools, nature of Greece, the four nearest other cars with Doppler | done; checked by measuring only: nobody has listened to it on a real computer yet |
| Roadside: walls, buildings, guard rails, trees, lamps, signs | done, faults left |
| Rain, spray, tyre smoke, wipers | done |
| All of Greece from OpenStreetMap | done; widths, lanes, medians, turning arrows, pavements and parked cars now follow the tags of the map and the room between the houses. Every road (2,625,539 roads, 466,016 km) was checked again on 27 December (fifth full run): no step or gap at any joint. Left: 10,995 rough places (a step above 42 cm within a metre, mostly where roads of different height lie beside each other), 6,419 rails, parapets or walls inside of the edge, 3,074 stretches without markings, 2,501 parked cars that leave less than 2.3 m, 1,816 corners of houses, 1,639 bridges and tunnels where the ground comes in, 985 low bridges, 849 roads that almost join, 526 roads high above the measured ground, 422 narrow roads with a gap in the surface, 68 one-way streets without a way out, 23 main roads that end nowhere, 11 seams |
| Places like the real ones | Athens: about 70 buildings and sights with their own model (Acropolis, Parliament, Library, University, Academy, Panathenaic stadium, temple of Zeus, Hadrian's arch, Herodeion, Lycabettus, stadiums, Niarchos centre), squares, parks and lawns with their outlines, 47 old quarters (Plaka, Nafplio, Corfu, Chania ...) with their floors, roofs and colours; Mykonos: windmills, Paraportiani, Little Venice, dry stone walls. Houses stand on their real outlines; most fronts are invented. Other cities have no sights of their own yet except for 660 mapped buildings |
| Workshop screen | done: cards with pictures of the parts, basket, card in instalments or cash, power curves; the pictures show the parts of the two BMWs for every car |
| 19 real cars with their own engine, gearbox, weight and driven wheels | done; numbers from memory of data sheets; the BMW M4, the BMW M3 (E46, 990,000 triangles), the Nissan Skyline GT-R (R34, 1,024,000 triangles, right-hand drive, drive to the front wheels as they are needed) and the Smart fortwo (614,000 triangles, engine in the back) have working instruments and doors, hood and boot that open, in three levels of detail; the other 15 have simpler models whose doors do not open |
| Economy, garage, jobs, races against 1 or 2 drivers, time trials, daily challenges, fuel, repairs, selling | done |
| Places in the world: car dealers and workshops that can be entered, petrol stations with nozzle and hose or attendant | done; not in the main menu any more |
| On foot: getting out and in, walking, running, menu with Y, repairs beside the road | done; gamepad not tested |
| Athens to Thessaloniki in ten minutes | done: long ways are driven in parts at real speed, 7.1 minutes of driving in the test; can be switched off |
| Navigation along the roads, traffic | done; toll bars missing |
| Damage | done: dents, broken lamps and glass, bent wheels, steam, on all cars; bumpers and mirrors come off only on the M4; the cars of others are not dented |
| Customisation with live preview: 32 places, engine swaps, forced induction, own ECU programmes | done for the four detailed cars; the other cars: paint, performance parts, neon and horns. Smart: two BRABUS kits, loudspeakers in doors, boot, nose and on the roof, double wing, colour of the frame, engine of a motorcycle; all of it weighs something and stands in the wind |
| Music in the car: six songs of our own, synthesized while they play; the loudspeakers that were bought decide how loud and how deep it is inside and in the street, their cones and the light tubes move with the bass | done; checked by measuring only (pitch, loudness, load of the processor 1.5 %); other players do not hear it yet |
| Picture in 4K: always drawn with 3840 x 2160 points when the player wants it, blades of grass up to 72 m, light thrown from surface to surface, eye that adapts to dark streets, real mirrors in both BMWs | done; speed on a real graphics card not measured |
| Finer physics: heat, pressure and wear of every tyre, side wind, slipstream, weight of the fuel; screen with all forces (F2) | done, 50 checks |
| Playing with other people: rooms in the game (same network by itself, internet with a code and UPnP), own server program, up to 32 players, names, messages, map, races, one clock and weather | done; checked on one computer with a bad line (15 % of the packets lost), not yet between two homes. There is no room that is always open until somebody runs `server/` |
| Computer cars | very few alone (a sixth of before), none online; races against one or two instead of three or five |
| New main menu, map of all Greece, collection | done |
| Final quality control | at the end of every version |
