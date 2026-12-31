# BeamLite

A small soft-body driving sandbox in the spirit of BeamNG.drive, written from scratch in C.
Five vehicles, picked with **V**: an angular stainless-steel electric pickup (a Cybertruck-style
wedge), the Sparrow, a modern compact sport hatchback (unbadged, proportioned after a current
C-segment five-door), a long-nose semi tractor in a red-and-blue flame livery (unbadged), a
black-and-white police SUV with a light bar and siren (**I**), a white box-body ambulance with a red
skirt, its own light bar and siren, and an airfield fuel truck that refuels the aircraft. It is one world: an airport on a
bay, a town with a proving ground, New York City and LaGuardia, strung along one highway by the
sea. Drive between them or press **M** to teleport.
Runs natively on macOS (Apple Silicon or Intel).

## Build & run (macOS)

```bash
xcode-select --install        # once, if you don't have the command line tools
./build.sh                    # uses Homebrew raylib if present, else builds it from source
./beamlite
```

(Optional: `brew install raylib` first and the build takes about 2 seconds.)

## Controls

| Key | Action |
|---|---|
| W / S or ↑ / ↓ | throttle / brake, reverse when stopped |
| A / D | steer |
| Space | handbrake (drift) |
| Mouse drag / wheel | orbit / zoom camera |
| C | dash cam from the driver's seat: dashboard, wheel, mirror, seats, pillars (drag to look around) |
| B | beam view: the node/beam skeleton, colored by stress and permanent deformation |
| N | spawn a parked truck 20 m ahead (side-on, to T-bone) |
| X | clear spawned trucks |
| G | drop the tailgate |
| V | choose vehicle (←/→, Enter) |
| M | teleport: pick a place to jump to (Esc to stay put) |
| J | traffic on / off |
| L | lighting: dusk / day |
| F2 | sun shadows + ambient occlusion on / off |
| F3 | customize menu: parts, tuning, paint and saved setups for the car you're in, the airliner or the helicopter |
| O | weather: dry / wet / rain / snow |
| Q | recover (fresh car, upright, in place) |
| R | reset to start |
| T / P | slow-mo / pause |
| K | clear skid marks |
| Y | collect the rubber duck in reach |
| E | fill up (or charge the electric pickup), stopped at a filling station's pump; in the fuel truck, refuel the airliner or helicopter beside you |
| Z | sound on / off |
| I | lights and siren on / off (police SUV, ambulance) |
| U | rebuild every knocked-down building and wrecked filling station (clears the rubble; anything parked on it is moved out) |
| Tab | fly the airliner on the airport's runway, then the helicopter on its pad, then back to the car |
| F | get out and walk (car slowed to a crawl, aircraft stopped on the ground); F again beside a car, the airliner or the helicopter gets you in |

On foot: **W / S** walk forward and back, **A / D** turn, **Shift** runs, **Space** jumps, **C**
looks through your own eyes. You can get into any car you walk up to (it becomes yours; traffic and
parked cars included), or climb back into the airliner or helicopter. You swim in the sea, walls and
tree trunks stop you, and a car that hits you knocks you flat for a moment. Police after you follow
you on foot too, and walking 30 m away from a crash counts as leaving the scene.

Flying the airliner (first **Tab**):

| Key | Action |
|---|---|
| Shift / Ctrl | throttle up / down |
| S / W (or ↓ / ↑) | pitch up / down: pull back to climb |
| A / D (or ← / →) | roll left / right |
| Q / E | rudder, and nose-wheel steering on the ground |
| G | flaps: up / take-off / full |
| Space | wheel brakes |
| C | nose camera |
| R | put the airliner back on the runway |

To take off: flaps to take-off, full throttle, keep it on the centreline with Q/E, and pull back
gently at about 135 kt. It lifts off after roughly 580 m. Let go of the keys and it holds wings
level and its pitch attitude. To land: flaps full, about 140 kt, throttle to idle, brake.

Flying the helicopter (second **Tab**):

| Key | Action |
|---|---|
| Shift / Ctrl | collective up / down (it hovers at about 50%) |
| W / S (or ↑ / ↓) | cyclic: nose down to fly forward / nose up to slow down |
| A / D (or ← / →) | cyclic: bank left / right |
| Q / E | pedals: turn left / right |
| C | cockpit camera |
| R | put the helicopter back on the pad |

The rotor takes about six seconds to spool up. Raise the collective until it lifts off, then ease
the stick forward. Let go of the stick and it returns to level; level it out and it slows down. Hop
out in the air (**Tab**) and it slows to a hover and lets itself down. Keep the blades clear: a tip
that touches the ground, a wall, a tree or a vehicle shatters the rotor, and losing the tail rotor
sends it spinning.

It is all one world. The places sit side by side along one long highway that runs east-west
through all of them, with the sea along the north. From west to east: **the airport** on its bay,
**the town** with the proving ground, **New York City**, and **LaGuardia** by the water. Wooded
hills lie between them, and you can drive from one end to the other (about 5 km).

The game opens on a two-second title card (any key skips it), then asks where to start: **The
Town**, **New York City**, **The Airport** or **LaGuardia**, each shown with an aerial view. Choose
with ←/→ and Enter, the number keys, or a click. The game starts on a dry, sunny day; **L** and
**O** change the lighting and weather. **M** opens the teleport menu at any time. It has a strip map
of the world and eleven places to jump to, including both ends of each town, the airport's runway
and causeway, LaGuardia's runways and a stretch of open highway. Pick one with the arrows and
Enter, or its number. **R** puts you back at the last place you started or teleported to. The
last eight entries, in blue, are for the aircraft: the airliner lined up at either end of every
runway (09 and 27 at the airport; 13, 31, 4 and 22 at LaGuardia), and the helicopter on the
airport's helipad or on LaGuardia's apron.
Pick one and the aircraft is brought there, you are put in it, and your car waits at that airfield's
terminal. **R** then resets the aircraft to that spot, and **Tab** gets you back in it. The
pictures are frames from the game itself and live in `assets/`; without them the screens fall back
to a plain backdrop.

Damage costs power. Up to 15% damage a car drives as new; beyond that the engine fades (about 70%
of its pull at 30% damage, 30% at 50%), and past 70% it is dead and the car only rolls. The HUD shows
the engine's remaining power under the damage bar. **Q** or **R** gives you a fresh car.

Fuel runs down as you drive: it goes with the throttle, so a tank lasts about five minutes flat out
(the semi longer, on two saddle tanks), and much longer at a cruise. The gauge sits above the speed; it
turns red and warns you when it is low, and an empty tank leaves the car coasting. The electric
pickup has a battery instead. There are seven filling stations on the south side of the highway:
one in each place, and three out in the country between them. Pull up beside a pump, stop, and press
**E** to fill up (or charge: every island has a charger at each end). It takes a few seconds and
stops if you drive off. **Q** recovers the car with the fuel it had; **R** starts over with a full tank.
Traffic never runs dry.

Filling stations can be wrecked. Clip a pump, a canopy pillar or the price sign at more than about
13 km/h and it is smashed off its base (a pump spills a little burning fuel). Hit a pump hard (about
37 km/h in the hatchback, 30 in the pickup, 22 in the semi or the fuel truck) and the whole station
goes up. The fireball throws everything within about 20 m, folding the near side of any car and
knocking you flat if you are on foot nearby (further and for longer the closer you stood), and
flattens the canopy, pumps and sign. The shop is blown in. The wreck burns for over a minute, and
there is no fuel there until **U** rebuilds it. Blowing one up counts like hitting a car: stay at the
scene, or the police come after you.

The airliner and the helicopter carry fuel too, shown on a gauge above the airspeed. The airliner's
engines burn it whenever they run: full throttle empties the tanks in about 20 minutes, and
idling burns a fifth as fast. The helicopter's engine burns it while the rotor turns (about 12
minutes at full collective). Run dry and the jets flame out, leaving you to glide; the helicopter's rotor winds down.
A red-and-white airfield fuel truck waits on the airport's east apron, by the helipad, and another
on LaGuardia's apron, by the helicopter's spot there. Drive one
within about 15 m of the airliner or the helicopter on the ground, stop, and press **E** to pump
fuel across (the helicopter fills in about 8 seconds, the airliner in about 16). **R** also puts an
aircraft back with full tanks.

Hit something nose-first or head-on at over 120 kt in the airliner or the helicopter (diving into
the ground or the sea, flying into a building, ploughing into a car, truck or another aircraft with
the nose) and the fuel goes up: a fireball rolls on the way you were going, pieces of skin are thrown
out, and the blast throws and crushes cars nearby and knocks over anyone on foot. You are thrown
clear and land on foot to one side of it, knocked flat. The wreck burns for over a minute. A belly
landing, a wingtip catching the ground or a car clipped by a wing only breaks the aircraft up, as
does any hit below 120 kt; rolling down the runway or landing on the wheels is fine at any speed.

The airliner's hull breaks into three or four pieces, the way real ones do, if you hit the ground hard
(a belly flop, a landing far too steep, sliding into something) or dive past 280 kt (level flight
tops out near 260) and hold it there for a second. It parts ahead of the wing and behind it, so the
nose, the centre with the wings and the tail come to rest at angles to each other; past 280 kt in the
air, and about half the time on the ground, a wing tears off at the root as well. Going up in a
fireball breaks it up too.

**Ambulance rescues.** A crash leaves someone hurt on the ground: a traffic car wrecked, a filling
station blown up, an aircraft that went up. A panel at the top of the screen says how far away
they are. In the ambulance, a red beacon and an on-screen marker show where. Stop beside them for
two seconds to load them, then get them to the nearest hospital's blue drop-off bay (one in each
region, with a red-cross sign: Town General, Midtown Medical Center in New York, Airport Medical, and
Queens Hospital at LaGuardia) before their condition runs out. A green beacon marks the bay. The
condition bar drains on the way (a longer trip drains it slower, so the nearest hospital is always
reachable at a steady pace), and every hard jolt costs: a kerb taken fast a point or two, a 60 km/h
wall hit about twenty. Ordinary braking and acceleration cost nothing. A station or aircraft blast
also sends an AI ambulance through the traffic, siren on: if it gets there first and you haven't
loaded the patient, it takes them.

Someone hurt out in the country between the towns, or more than 700 m from any hospital, is an
**airlift**: the ambulance can't take them. Land the helicopter within 15 m of them, then fly them
to the helipad (a grey pad with a yellow ring and an H) by the nearest hospital.

**Shifts.** Press **1** in the ambulance or the helicopter to go on call. Calls come one after
another, about four seconds apart: in the ambulance, someone on a street in the region you are in;
in the helicopter, an airlift out in the country. Crashes still come first. Each delivery scores ten
points per percent of condition left, times a streak multiplier that rises by 0.5 with each save in
a row, up to x3. Losing a patient, or letting the other ambulance take one, resets it. Press **1**
again, or get out, to go off duty and see the shift's total.

The town has the proving ground: a launch ramp straight ahead, a
crash-test wall behind you, concrete pillars, a warehouse district off a service road to the right,
and forest on the hills past ~100 m. Saplings and young trees snap when you hit them; mature
trunks stop you dead. Street lamps and traffic-signal posts are solid too: a slow car is stopped by one, a fast or heavy one
shears it off, and it goes dark and falls where it was hit. Hit a tree or a post square on at 120 km/h
or more in a car (not the semi or the fuel truck) and the car is torn in two where it struck: front and
back, each with its own pair of wheels, and it won't drive again. The post or trunk holds, and whoever
was in the car is a casualty for the ambulance (if it was you, one is sent). Every building in the world can be knocked down: hard hits punch holes in
the walls and throw out masonry, and once a building has taken enough it collapses into a rubble
pile you can drive over. A fast car takes out a house, a semi gets through warehouses and
apartment blocks, and the towers, hangars and terminal take several big hits (or the airliner).
Press **U** to stand them all back up.

The duck hunt is optional: tick **Find the ducks!** on the start menu (or press F there) to switch it
on; it is off by default. With it on, 40 small rubber ducks are hidden, ten in each place: tucked behind buildings, at the foot of trees, out in the
fields and forest, and one per place on a low flat roof (9 m or less): drive into the building
and the knock shakes the duck off onto the ground beside the wall you hit. By each airport, two are afloat. Get within
a few metres of one in whatever you are driving or flying and a prompt comes up: press **Y** to
collect it. The count shows at the top of the screen.

- **The Town**: two small towns up the cross road to the left (+z), with avenues, side streets and
  pavements: houses, shops, apartment blocks, a couple of towers and warehouses, with saplings
  along the kerbs, and a dirt washboard section on the cross road.
- **New York City**: Midtown, with the Times Square "bowtie" where Broadway crosses 7th Avenue on a
  diagonal (you start facing up 7th Avenue toward it). Towers of 55–140 m fill the blocks wall to
  wall. A screen-clad wedge tower stands in the south gore and red grandstand steps on the
  pedestrian plaza. Animated LED billboards cover the facades around the square: original abstract
  content (tickers, video walls, colour-cycling spots), no real brands. They spill coloured light
  onto the street and smear across the wet road. There are zebra crossings, lane lines, street
  lamps and yellow cabs parked on 7th Avenue.
  Around that core the same grid of avenues and cross streets carries on to the edge of the city,
  about 290 buildings in all with towers up to 190 m, so every street ends in more city instead of
  forest. Tall buildings step back as they rise and carry cornices, mechanical floors, masts with
  warning lights or timber water tanks. Pavements are 3 m wide with kerbs, street trees, hydrants,
  litter bins, newspaper boxes, mailboxes, parking signs and subway entrances with globe lamps.
  Orange-and-white steam stacks and manholes breathe steam. The furniture is scenery: it doesn't
  collide. South of the highway are a warehouse district and wooded hills.
- **The Airport**: you start on the access road heading north toward a glass terminal, with a
  departures forecourt under a canopy, taxis at the kerb, and two car parks. Past the terminal,
  airliners sit nose-in at five gates with jet bridges, a control tower glows over the apron, and
  floodlight masts light it. Beside the tower is a helipad with a helicopter you can fly, a windsock
  and green edge lights. East of it, three maintenance hangars line their own apron, and an airliner
  stands outside the big one. Two more hangars sit west of the terminal (one with an airliner
  outside), and north of it all is runway 09/27. Like the runways at SFO, it runs 1.5 km out into a bay on a causeway, with piano keys,
  touchdown bars, numbers, edge and threshold lights and approach lights. A blue-lit taxiway runs
  alongside. Across the runway from the terminal is the north apron. Four more hangars and a row
  of service buildings face the runway from it: two cargo sheds, the fire station and an office
  block. Three taxiway crossings over the runway connect it to the south side. The bay lies north
  of the field; east of it the bay reaches down into an inlet that the runway crosses on its
  causeway, with the highway running along the inlet's south shore toward the town. The pines by
  this warm stretch of coast are umbrella pines.
  An airliner waits lined up on runway 09: press **Tab** to fly it, and **Tab** again to fly the
  helicopter (see above). The parked aircraft are soft bodies and the buildings are solid.
- **LaGuardia**: laid out after New York's LaGuardia Airport, turned 45° so its two runways run
  along the axes. Runway 13/31 runs along the north shore and out onto a pier in the bay. Runway
  4/22 crosses it near its east end and runs 450 m out over the water on a long pier. Terminal B,
  a 400 m glass hall, has two glass concourses with airliners at the gates and jet bridges.
  Terminal C stands to the east with its own concourse, and the control tower (68 m) stands
  between them. On the west shore, where Bowery Bay cuts in, is the round Marine Air Terminal,
  buff brick with a blue-and-gold frieze and a dome. There are two hangars and a cargo shed, three
  car parks full of cars, taxiways with holding lines and lead-in lines, airfield lights, and cabs
  and a Port Authority police SUV and an ambulance at the Terminal B kerb. Flushing Bay is open water to the east.
  The highway is the parkway along the south. Across it are a few streets of Queens: houses, shops
  and apartment blocks.
- **Between them**, the highway runs through open, wooded, rolling country, and big hills rise to
  the south. Far out, the hills are wooded with oaks and pines, and winding roads lead to
  villages with tiled roofs. That outlying scenery (woods, villages, roads) is for the view: it is
  not solid.

**Customize menu (F3).** A panel on the left for whatever you're driving or flying, used with the
mouse. Each vehicle type keeps its own setup.
- **Parts**: a searchable tree of parts, each picked from a dropdown. For cars: engine tune, fuel
  tank, brakes, suspension, tyres, wheels, door mirrors, roof spoiler and glass tint (the eye
  hides mirrors and spoiler). For the airliner: turbofans, tanks, winglets and paint scheme. For
  the helicopter: turboshaft and tanks.
- **Tuning**: sliders with a value box, step arrows and a reset arrow, grouped like the real
  thing. Cars get brake force, power, front/rear torque split, spring rate, damping, ride height,
  steering lock, rear steer, tank size, ballast and aero drag. The aircraft get thrust or rotor
  power, tank size, wheel brakes, stick authority and the helicopter's tail rotor.
- **Color**: swatches and red/green/blue sliders. The aircraft have a body and an accent colour.
- **Save & Load**: name a setup, save it, load or delete it later. Setups are kept in `configs/`
  next to the game.
- **Debug**: repair in place, fill the tanks, beam view, reset everything to stock.

With **Live updates** on, changes take effect as you make them; turn it off and press **Apply**.
The curved arrow at the bottom throws away changes not yet applied. A change a car can only take
when it is built (torque split, ballast, mirrors, spoiler) rebuilds it where it stands, keeping its
speed, paint and fuel; that also repairs it.

## Development

```bash
make test             # headless: physics, the world as loaded, audio
make test-render      # the lighting passes, drawn for real (needs a display)
make test-controls    # keys pressed in the real game, and what they did (needs a display)
tools/check.sh save   # before a change that should not alter behaviour...
tools/check.sh        # ...and after it: same test output, scripted runs and screenshots?
```

`tests/test_render.c` draws one scene at the map origin and again kilometres away, through the real
shadow, occlusion and atmosphere passes, and fails if the pictures differ: positions rebuilt from
the depth buffer must not lose precision far from the origin.

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): where everything lives, and how to add things.
- [docs/HOW_IT_WORKS.md](docs/HOW_IT_WORKS.md): the physics, traffic, rendering and sound.

Every test fails with a non-zero exit status, and says what was wrong.

- `tests/test_physics.c`: acceleration, braking, cornering, crashes, trees, buildings, traffic, the
  aircraft, ducks, damage and the police, each held to a range. It also writes wireframe snapshots
  (`build/test_physics pursuit` runs only the police pursuit check).
- `tests/test_world.c`: every vehicle put at every teleport spot, the parked cars, traffic and the
  aircraft rest unharmed; the airliner and helicopter brought to each of their spots stand clear of
  buildings and other aircraft, reset there, and the airliner has open runway ahead; no land by the shore lies below the sea; street poles stop a slow car and
  give way to a fast one.
- `tests/test_audio.c`: every sound is rendered without opening an audio device and its level checked
  (`build/test_audio sounds.wav` also writes them all out to listen to).
- `tests/test_controls.sh`: presses keys in the game and checks the result.

GitHub Actions runs `make test` and the build on every push (`.github/workflows/test.yml`).

`tests/test_render.c` draws one scene at the map origin and again kilometres away, through the real
shadow, occlusion and atmosphere passes, and fails if the pictures differ: positions rebuilt from
the depth buffer must not lose precision far from the origin.

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): where everything lives, and how to add things.
- [docs/HOW_IT_WORKS.md](docs/HOW_IT_WORKS.md): the physics, traffic, rendering and sound.

`tests/test_physics.c` runs acceleration, braking, cornering, a tailgate drop, a 60 km/h wall crash,
a ramp jump, a T-bone, trees, buildings, aircraft and more, and writes wireframe snapshots
(`build/test_physics pursuit` runs only the police pursuit check). `tests/test_audio.c` renders every
sound through the synthesiser without opening an audio device and checks its level
(`build/test_audio sounds.wav` also writes them all out to listen to).

## Ideas for next steps

Per-pixel lighting from nearby lamps; screen-space reflections on chrome and paint; node-beam wheels and tyres; opening doors and frunk; self-collision so crushed panels
stack up instead of passing through each other; slip-angle tyre model; Metal renderer; Doppler shift and echoes off buildings.
