# How BeamLite works

What the simulation, renderer and synthesiser do. For where the code lives, see
[ARCHITECTURE.md](ARCHITECTURE.md).

- **Vehicles** are entries in a definition table (`VehicleDef` in `src/sim/car.h`, filled in by `src/sim/vehicle_defs.c`). Each entry sets the
  body's stations (up to 24) (position, floor, sill, beltline and roof heights, roof width, wheel arches,
  bulkheads, door seams, and which gaps are glass), plus widths, mass layout, structural zones and
  stiffness, wheels and suspension, engine, brakes, drive split, rear steer and lights. The same
  builder turns any entry into nodes, beams and skin.
  - *Stainless pickup*: 5.68 m, 3.1 t, ~600 hp dual-motor AWD, rear steer, detachable tailgate,
    0–100 km/h in 4.6 s.
  - *Sparrow hatchback*: 4.37 m long, 1.79 m wide, 1.45 m tall, 2.64 m wheelbase, 1.35 t,
    ~127 hp 2.0 L front-wheel drive, on 18" wheels. 21 stations: a sloping hood into a raked
    windshield, a roof that peaks over the front seats and falls to a spoiler over a raked hatch,
    a window line that kicks up into a pointed rear quarter window, round arches and flared rear
    haunches. Drawn with smooth-shaded clear-coat paint (no panel outlines, just shut lines),
    door mirrors, a roof spoiler, a black grille, intake and diffuser, and dark ten-spoke alloys.
  - *Police interceptor*: a full-size five-door SUV, unbadged. 5.04 m long, 1.96 m wide, 1.78 m
    tall, 3.03 m wheelbase, 2.25 t, 400 hp through all four wheels. Black with white doors and roof,
    a push bar on the nose and a red and blue light bar on the roof. **I** switches the lights and
    siren on and off together: the bar flashes each side in turn and washes the road red and blue
    after dark, and the siren wails from wherever the car is.
  - *Ambulance*: a box-body van, unbadged. 6.0 m long, 2.1 m wide, 2.7 m tall, 3.9 m wheelbase,
    3.6 t, rear-wheel drive. A short hood and steep windshield, the cab roof rising into a square
    patient box with a big side window. White, with a red skirt broken by the wheel arches, a red
    bumper, amber marker lamps high on the box, and red panels on the rear doors. Its light bar sits
    on the box's front edge and works like the police SUV's (**I**).
  - *Long-nose semi*: a classic conventional tractor with a sleeper, bobtail. 8.25 m long, 3.0 m
    tall, 8.2 t, ~600 hp, three axles with tandem drive: six wheels in the physics, duals on the
    rear. The node/beam body is the narrow hood, cab, sleeper and bare frame. The chrome bumper,
    barred grille, twin headlamps, fenders, air cleaners, exhaust stacks, fuel tanks, visor, mirrors
    and fifth wheel are drawn on those nodes, so they move with the damage but don't collide
    themselves. The flames are a procedural pattern in the paint shader: red-orange tongues with a
    pinstripe, licking back from the nose over deep blue, with tone-on-tone ghost flames behind.
    0–100 km/h in 8.2 s, 100–0 in 36 m.
- **Body**: 18 cross-section rings along a 5.68 m body, 9 nodes each (floor centre, floor
  edges, sills, beltline crease, roof/sail edge), shaped by the signature profile: one straight
  line from the nose up to the roof apex, another from the apex down to the tail. The rings form a
  monocoque shell (longitudinal members plus shear-panel diagonals) with full bulkheads at the
  nose, axles, cabin rear and tail, and lighter ones at the dash and B-pillar. Long rails run along
  the floor, beltline and roof. 168 nodes, about 1250 beams, 326 flat-shaded facets.
- **Zones**: soft crumple zones at both ends, a stiff stainless safety cell around the cabin,
  softer door skins, a stiff frame and battery floor, and reinforced suspension towers.
  Mass sits low: about 3.1 t, with the structural battery pack and drive units carried by the
  floor nodes.
- **Deformation**: past its yield point a beam's rest length follows the deformation, so dents
  stay. Beams stretched past 130% tear.
- **Glass**: the windshield, glass roof, rear glass and four side windows are separate panels.
  Each one shatters into shards when its frame is distorted by more than 3%.
- **Tailgate**: a separate rigid part. Hinge joints hold the bottom corners and latch joints hold
  the top; each snaps at its own strain limit. Check-strap cables catch it level when it drops,
  and rubber stops keep it from swinging into the bed. It can pop open in a rear hit or come off
  entirely.
- **Chassis**: raycast struts (spring + damper + bump stop) on 35" tyres with a friction-circle
  tyre model. Dual-motor AWD (~600 hp, 0–100 km/h in about 4.6 s), rear-wheel steering
  (up to ~10°, counter-steering at low speed) and a handbrake for drifting.
- **Fuel**: each car carries a tank (`Car.fuel`, 0..1) that empties with the throttle, at a rate
  set per vehicle (`tankSecs`: seconds of full throttle per tank). Below 1.5% the drive fades out, so
  an empty car coasts. The filling stations (`src/maps/stations.c`) sit off the highway's south
  kerb: their forecourts count as paved ground, the ground under them is graded level, region
  builders and trees keep off them, and pumps and canopy pillars are solid boxes that the renderer
  draws as part of the station (`BOX_DRESSED`; `Box.stn` and `Box.part` say which station and which of
  its nine parts). How hard a part is hit is the vehicle's closing speed into it times
  (mass / 1.5 t)^(1/4). It is not the summed contact impulse, which keeps growing while a car leans on
  a pump. Past 3.6 m/s the part is smashed off; past 9.8 m/s on a pump, `sim/blast.c` blows the
  station: all its parts go, the kiosk's damage is set to its strength so it collapses the usual way,
  and every node within 22 m gets a kick away from the blast of 24 m/s × (1 − d/22)², so the near
  side of a car moves more than the far side and it crumples. The player on foot gets a gentler kick
  on the same falloff (`me_blast` in `game/walker.c`) and is knocked down for 2.5 to 5 s. `gfx/stations.c` keeps each part's
  vertex ranges in the city models so it can blank them without a rebuild, then adds a separate
  wreck model and the fire. The game stops fuelling there and, if the player did it, treats it like
  a hit-and-run (`law_crime`). Stopped with the car's centre beside a pump island,
  E fills the tank (or the pickup's battery) over a few seconds. Aircraft have `Airframe.fuel`
  too: the airliner's engines burn it while they run (`sim/airliner.c`), the helicopter's while its
  engine drives the rotor (`sim/heli.c`), and without it there is no thrust and the rotor winds down.
  The airfield fuel truck (`VEH_FUELTRUCK`: a cab-over tanker whose tank is part of its body) refuels
  a grounded airliner or helicopter within 15 m when stopped (`game/simulate.c`).
- **Collisions**: nodes collide with the terrain (heightfield) and boxes with friction.
  Truck-to-truck contact uses node spheres, checking only nodes inside the overlapping bounding boxes.
- **Traffic** (`src/sim/traffic.c`): each place's streets form a grid of junctions. Signals alternate
  between the two axes, with 2.5 s of all-red clearance and offsets staggered between junctions.
  About 8 AI cars drive the grid on the same soft-body physics as the player. They stay in the
  right-hand lane, follow curved paths through junctions (swinging wide on right turns, and turning
  left only where nothing else goes), and slow for corners. They stop for red, and for yellow when
  they can stop comfortably, and keep a gap to whatever is ahead, the player included. Wrecked,
  flipped, off-route or deadlocked cars respawn out of sight. At the airport the landside roads
  are unsignalised, and cars just loop around the terminal; at LaGuardia they loop the parkway,
  the access roads and the frontage road. The highway past the ramp and through the crash wall is
  left out of the routes. Traffic lights stand in every place that has them, but the AI cars drive
  only where you are: cross into another place and the traffic (and any police chase) is dealt
  again there, out of sight.
- **Police**: one traffic car in six is a patrol SUV. Hit another car and you are told to stay at
  the scene: wait 12 s and you are free to go, but drive more than 30 m away (or hit a patrol car)
  and it is a hit-and-run. Every patrol car then switches on its lights and siren, ignores the
  signals and comes after you: along the streets toward you while you are out of sight, pulling out
  to pass other traffic, then straight at you once it can see you, sitting on your tail at your own
  speed. A wrecked or wedged patrol car is replaced by another from out of sight. It ends when you
  stop beside a patrol car for 3 s (busted) or keep every patrol car more than 95 m away for 12 s
  (lost them). Turning traffic off calls it off.
- **Airliners**: each parked airliner is a ~40 t node/beam airframe of 246 nodes and 1560 beams,
  resting on its landing gear. The fuselage is a tube of 10-node frames joined by stringers and
  shear diagonals. Wings and stabilisers are two-layer boxes, and the engines hang on pylons. Every
  beam runs at the integrator's stiffness limit for its node masses, so the airframe carries its own
  weight (the tail droops a few centimetres) but dents, bends and yields where you hit it.
  Car nodes collide with the airframe's skin triangles as well as its nodes, so nothing slips
  through the gaps of the coarse structure. An airframe settles when the world is built, sleeps at zero
  cost, and wakes when a car comes within a metre. The beam view (**B**) shows its structure.
  They are drawn all white with a warm pale belly (`gfx/aircraft_draw.c`): dark cockpit glass, three
  cabin windows to each frame bay, a door outlined at each end of the cabin, upturned winglets, and
  round white engine cowlings with a dark fan face, a spinner and an exhaust cone. The windows, doors
  and winglets are laid on the deforming skin, so they dent and tear with it.
- **Flight**: the airliner flies the way BeamNG's aircraft do. There is no rigid-body flight model,
  only forces on nodes. Each lifting surface (three panels per wing, the centre section, both
  stabilisers and the fin) is a quad of nodes. Every substep it reads its own velocity through the
  air and its own angle of attack, and pushes along its normal at its quarter-chord. Lift grows
  with the angle up to about 15 degrees, then the panel stalls. Ailerons, flaps, elevator and rudder
  change a panel's effective angle. Each engine pushes 80 kN on its own nodes, so thrust, lift and
  weight all reach the fuselage through the beams. The wheels roll along the fuselage axis, grip
  sideways, steer at the nose and brake on the mains. Two assists make it flyable on a keyboard:
  control throws shrink as speed rises, and with the keys released it levels the wings and trims
  out pitch rate.
- **Helicopter**: a ~2 t light utility helicopter (after the H125 class) built the same way: 72
  nodes and 474 beams forming a cabin of five frames, an engine deck, a tapering tail boom with fin
  and stabiliser, a mast placed over the centre of mass, and skids on cross tubes that yield before
  the cabin does. It also flies by forces on nodes. The rotor's thrust acts on the rotor head along
  the mast and grows with the square of rotor speed and with collective. It falls off as the
  helicopter climbs through its own downwash, which is what turns a fixed collective into a steady
  climb or descent, and it gains a little in ground effect and with forward speed. The cyclic and
  pedals run through a stability-augmentation loop like a modern helicopter's: the stick commands a
  pitch and bank angle, the pedals a yaw rate, and in forward flight the tail weathervanes it into
  coordinated turns. The loop's output is an angular acceleration applied to every node as
  m (α × r), so it turns the airframe without pushing it anywhere. Its authority is the rotor's: none
  at rest, and full only once the rotor carries the weight. Blade tips are tested against the
  ground, buildings, trees, vehicles and other aircraft every substep, and a strike breaks the rotor
  in a burst of fragments and sparks. Low over the ground the downwash blows dust (or spray over
  the bay) out from under it.
- **Crashes**: an airframe beam that is permanently crushed or stretched past a limit snaps, so a
  hard impact breaks the airliner into pieces. Past a damage threshold it is wrecked: engines and
  controls die and the buckled wings stop lifting. Skin whose frame has pulled apart is no longer
  drawn, so breaks show as gaps. Wreckage scraping the ground throws dust and sparks. Breaking
  up on land, or violently on water, starts a fuel fire with smoke that burns down over about a minute.
  A nose-first or head-on hit at over 120 kt sets the fuel off (`airframe_check_blow` in
  `src/sim/blast.c`, checked 150 times a second). Within half a second of being over 120 kt, it
  counts when the airframe loses more than 5 m/s against its velocity a tenth of a second earlier
  while it was diving steeper than 10 degrees (into the ground or the sea), or with at least 70% of
  the loss along its nose (a wall, a hangar). It also counts when its nose (ahead of the centre by a
  third of the way to the nose, within the fuselage's width, closing mostly along the nose) meets a
  car or another aircraft at over 12 m/s (an airliner can flatten a truck without slowing much). A
  belly landing comes in nearly level and loses vertical speed; a wingtip or a slide loses it across
  the nose: those only break it up. Then it is wrecked, a third of the beams near its centre let go, and a blast
  (`world_blast`: 34 m and 26 m/s for the airliner, 20 m and 18 m/s for the helicopter) kicks every
  node near it, its own included, so it comes apart. The renderer adds a fireball carried on at a
  third of its speed, smoke, sparks, skin debris and, over the bay, a burst of spray. The pilot is
  thrown clear: on foot, to one side of the blast, and knocked down by it (`game/simulate.c`).
  The airliner also breaks up into three or four pieces (`airframe_break_up` in `src/sim/blast.c`):
  near the ground (under 8 m), when its downward speed is stopped by more than 4 m/s against its
  velocity a tenth of a second earlier (a firm landing comes to under 1.5, a 9 m/s belly flop to 5.6)
  or it loses more than 12 m/s from any direction; in the air, after a second over 280 kt; and
  whenever it blows up. Every beam crossing a seam lets go: through the fuselage ahead of the wing
  (between frames 4 and 5, or 5 and 6) and behind it (11 and 12, or 12 and 13), and, in the air or
  on about half of ground hits, at one wing root (that wing with its engine and main gear). Which
  seams is fixed by the airframe's seed. Lifting panels that bridge a seam are dropped, and the nose,
  tail and torn wing get a twist apart about their seams so they come to rest at angles.
  `airframe_pieces` counts what is left holding together.
- **Rescues** (`src/game/rescue.c`): one casualty at a time, placed on clear dry ground near a
  traffic car that passes 35% damage, a filling station blast or an aircraft blast. In the
  ambulance, stopped within 9 m of them for 2 s, they are loaded. Their condition (100 to 0) loses
  0.1 a second while they wait, and once aboard enough to spend half of it on a steady trip: 50
  over an ETA of 30 s plus the straight-line distance at 11 m/s (40 m/s by helicopter). On top of
  that, the carrier's acceleration (its velocity change per frame, smoothed over 0.08 s) past
  8 m/s^2 costs 1.5 points per m/s of speed change beyond it: firm braking is under the line, a
  60 km/h wall hit costs about 20. Stopped within 9 m of that hospital's bay (`HOSPITALS` in
  `src/maps/spawn.c`), they are handed over for ten points per percent left, times 1 + 0.5 per
  save in a row (at most 3). A casualty between the regions or over 700 m from every hospital is
  an airlift: the helicopter loads them landed within 15 m and delivers to the hospital's helipad,
  found by `hospital_helipad` (the nearest spot 20 to 80 m from the bay where `landing_clear`
  passes: dry, level within 1.5 m, nothing solid up to rotor height within 8 m and no tree
  canopy reaching in; open ground first, then anywhere off the traffic lanes). On shift (**1**),
  `new_call` puts the next casualty 4 s after the last one: on a street 150 to 600 m away in the
  ambulance, or on clear open ground between the regions 600 to 1500 m away in the helicopter. Station and aircraft
  blasts also call `traffic_dispatch_ambulance` (`src/sim/traffic.c`): the AI car furthest from the
  player is rebuilt as an ambulance at least 80 m from the scene and out of the player's sight,
  and routes to the scene the way a patrol car routes to the player in a pursuit (signals ignored,
  siren on, straight at it once in sight). It pulls up within 22 m. Six seconds after it stops there,
  if the player has not loaded the patient, it takes them and rejoins the traffic.
  In the bay, drag rises with speed, so water stops a fast node almost dead: a dive tears the
  airframe apart in spray, while a gentle ditching leaves it whole and afloat. Flames go out
  under water.
- **The sea and far terrain**: the ground near each place and along the highway is meshed at 2 m
  in 300 m chunks (each also has a 10 m version for drawing far away). One coarse 50 m sheet covers
  everything out to 6 km and ducks under the fine chunks. The sea is drawn only where there is sea,
  as a flat sheet shaded with rippling normals, a Fresnel reflection of the sky and sun glitter.
- **Regions**: the world is a table of regions (`Region`, in `src/maps/regions.c`), each one of the
  original maps placed at an offset along the highway. `world_init` builds each in its own frame,
  in turn, as it always was (and from its own seed, so each comes out the same). The builders'
  `add_building` and friends move what they make into the world. At run time the terrain, the
  coast, the roads and the traffic grids look up the region a point falls in and work in that
  region's frame. The renderer does the same for its street dressing: `mb_push` shifts each
  region builder's vertices into place. The world is built once per run (then copied), and the
  collision grid covers the whole strip.
- **World**: the towns are generated from a fixed seed: lots are laid out along each block's
  street edges, then yards and the forest are filled in. Areas the headless test drives
  through are kept clear. Buildings collide as boxes; trees collide as trunk cylinders. A node
  hitting a building wall faster than 2.5 m/s adds its impulse to the building's damage; strength
  scales with volume^(2/3) by building type (`BLD_STRENGTH_K` in `src/sim/common.h`). Past it the box stops
  colliding and a rubble mound rises into the terrain height, so wheels and nodes ride on it. The
  renderer blanks the building's vertex range in the baked city mesh in place, sinks a copy of it
  into the dust, and scatters chunks that settle on the ground. A tree
  snaps once the impulse it takes in a short window passes a limit set by its trunk radius, then
  falls like a toppling rod in the direction it was hit. A car (not the semi or the fuel truck)
  whose own velocity is 120 km/h or more, at least 60% of it into the trunk, is torn in two
  (`car_split` in `src/sim/car_state.c`, flagged in `collide_static` and done once that car's
  collision pass is over): every beam across the gap between two body rings nearest where it struck
  lets go, kept to the middle 40% of its length so a head-on hit takes the nose and front wheels off
  the cabin, and the skin triangles across that gap are dropped so each half shows an open end. A
  split car has no drive, cannot snap the tree or post it hit (it wraps round it), and calls out a
  casualty beside it (`rescue_frame`; for the player's own car with an AI ambulance sent). A uniform 6 m grid makes the collision
  checks cheap (about 70 buildings, about 1000 trees). Standing trees are baked into one mesh per
  50 m patch, which is rebuilt when a tree in it falls. The renderer bakes the buildings into one
  flat-shaded mesh, with windows, doors, shopfronts, gable roofs, chimneys and rooftop plant.
  The chase camera pulls in so buildings never block the view.
- **City facades** (`src/gfx/shaders/city.c`): New York's buildings are plain boxes, a few dozen triangles
  each, and a shader draws the facade on them per pixel. A wall carries one of six styles in its
  vertex alpha: blue or green curtain wall, brick, limestone, dark piers, concrete ribbons. Street
  level gets shopfronts with displays and coloured sign bands. Above that are bays of windows that
  reflect the sky by day and light up at dusk: offices a floor at a time in cool white, flats one
  by one in warm light, some with blinds half down. Far away, where a bay is smaller than a pixel,
  the wall fades to its average so it doesn't shimmer. Position along the wall comes from the
  object-space position and a normal rebuilt from derivatives, so the pattern stays put on a
  building while it collapses.
- **Building materials** (`src/gfx/shaders/city.c`, `material()`): everywhere else, the same shader lays a
  surface on each wall and roof, measured in metres: brick in stretcher bond with mortar and the odd
  overburnt brick, lapped boards, weathered render, ribbed steel sheet, concrete panels with joints
  and tie holes, clay pantiles, slates, plank doors, and window glass that mirrors the sky. Houses
  are brick, boarded or rendered under tile or slate, with framed, barred windows on a concrete
  footing; hangars and warehouses are sheet steel; the terminal and control tower are concrete and
  glass; the airfield fire station is red brick with a row of appliance doors.
- **Customize menu** (`src/game/customize.c`, F3): each vehicle type has a setup of tuning values,
  part choices and paint. For a car the setup becomes a tuned copy of its `VehicleDef`, and the
  player's car points at it (`car_build_def` in `src/sim/car_build.c`). Most values (brakes, power,
  springs, damping, ride height, steering, tank, drag, tyre grip, glass tint) are read from the
  definition every substep or frame, so they change at once. Torque split, mass and the
  mirror/spoiler nodes are fixed when the car is built, so a change to those rebuilds the car in
  place with its speed, paint and fuel. The aircraft have multipliers in their `Airframe`
  (`thrustK`, `brakeK`, `tankK`, `authK`, `yawK`) and a `look` with body and accent colours,
  scheme and winglets for the renderer. Setups save as plain text, `configs/<vehicle>_<name>.cfg`.
- **Vehicle paint** (`src/gfx/shaders/objects.c`): vehicles and airliners are shaded per pixel. Each vertex
  carries a normal and a material: clear-coated paint, flame livery, chrome, glass, satin trim,
  rubber or brushed stainless. Diffuse light matches the world's baked lighting. On top come a
  Fresnel reflection of the procedural sky (with clouds), the ground and a dark skyline, and a sun
  highlight. Chrome and stainless are mirrors of that environment, sharp or blurred.
- **Ground**: terrain keeps its baked vertex lighting but a shader redraws the surface per pixel:
  lush and dry grass in patches, grain up close, bare rock where the slope steepens, dark canopy
  where woodland is marked, and grain and staining on tarmac. The bay has turquoise shallows and
  surf along the shore.
- **Trees**: each tree is a trunk that forks into limbs carrying dozens of leaf clusters: crossed
  cards cut out by a generated oak-leaf texture, lit as if they lay on the crown's rounded surface
  and darker toward its heart. Broadleaf trees are white oaks, wide as they are tall; firs are
  whorls of drooping boughs; the airport grows umbrella pines. Three variants of each are mixed.
- **Sun shadows**: a 2048² shadow map, an orthographic view down the sun's rays covering 60 m
  either side of your car. It is redrawn every other frame while you are almost still, and every
  frame once you are moving: a map one frame old puts moving shadows a frame behind, which at flying
  speed makes them jump back and forth. Buildings, trees, vehicles and airliners
  cast. The post pass looks each pixel up in it. Because the world's sunlight is baked into its
  colours, a shadowed pixel is scaled back to its ambient-only share, using a normal rebuilt from
  depth. Soft edges come from six rotated samples.
- **Ambient occlusion**: computed from the depth buffer at half resolution (eight samples in the
  hemisphere over each pixel), blurred, and multiplied in. It darkens creases, wheel arches and
  where things meet the ground. **F2** turns shadows and occlusion off together.
- **Rendering** (`src/gfx/post.c`, `src/gfx/shaders/`): the world is drawn into a half-float HDR buffer with a depth
  texture. The near clip plane is 0.1 m on the ground. From the flight chase camera it is up to 4 m
  (kept under half the camera's height), and 0.5 m in the airliner's nose view (`frame_near` in
  `game/draw.c`). The depth buffer's precision scales with it: at 0.1 m, layers a few centimetres
  apart, like runway paint and the trim on a hangar wall, fight for the same depth beyond a few
  hundred metres and flicker. The shaders that turn depth back into distance take the near plane
  as `zNear`. Ground paint is drawn with its own shader (`MARKINGS_FS`). Each stripe carries its
  width, and one thinner than about a pixel and a half on screen is faded to the share of the
  pixel it covers, so distant runway lines do not blink as the camera moves. A post pass rebuilds each pixel's world position from depth, then draws the sky
  (gradient, sun, procedural clouds) behind everything and blends exponential height fog over it.
  Bright areas are blurred at three resolutions for bloom. Last comes edge-directed
  anti-aliasing, ACES tone mapping, a cool-shadow/warm-highlight colour grade, a vignette and
  dithering. Lighting is baked into vertex colours from the active preset's sun and ambient
  colours, so switching presets rebuilds those meshes. Lit windows, lamp lenses and the
  truck's light bars draw brighter than white, so they bloom. Street lamps, wall lamps over doors
  and the headlights add additive pools of light on walls and the road.
- **Wet roads**: the ground writes 1 into the scene buffer's alpha and everything else writes 0,
  so only real ground can be wet. Up-facing ground is classed as asphalt, pavement or other from
  the road layout, with procedural puddles. A screen-space reflection ray is marched through the
  depth buffer at 1/3 resolution, falling back to the sky on a miss. The result is blurred mostly
  vertically, the way wet asphalt streaks lights, and composited after darkening the wet surface.
  Damp asphalt gets a sheen; puddles are nearly mirrors. Rain adds falling streaks and fine
  ripples. Any wet road throws spray off the tyres, and costs about 15–20% of tyre grip.
- **Snow**: snow cover is baked into the terrain, roofs and tree tops, wherever a surface faces
  up. Ploughed roads keep less of it and steep rock sheds it. Snowflakes drift as soft sprites
  around the camera. The sky turns overcast with thicker haze, every rolling wheel leaves a track,
  and tyre grip halves (the Sparrow's 100–0 km/h stop goes from 36 m to 66 m).
- **Sound** (`src/audio/audio.c`): everything is synthesised as it plays; there are no sample files. One
  stereo stream mixes continuous voices, which the game steers every frame, with one-shot voices
  for events. Sources are placed by distance and panned by where they are relative to the camera.
  - Engines: the hatch is a four-cylinder (harmonics of its firing rate, brighter under load), the
    semi a diesel six with injector clatter. The pickup is electric, so it has no engine sound:
    silent at rest, then a thin motor whine that climbs with speed. The physics has no
    gearbox, so engine speed comes from road speed through made-up gears, and wheelspin lets it
    rev. Your car and the three loudest others each get a voice. The police SUV's siren is an
    electronic wail, sweeping up in a second and a half and slowly back down.
  - Helicopter: blade slap three times per rotor turn, a turbine whine and the tail rotor's buzz,
    all following rotor speed and collective. Airliner: exhaust roar, the whine of two fans
    slightly out of tune, and a spool-up that takes a couple of seconds.
  - Around you: wind that rises with speed, tyre roar, squeal when a tyre slides (quieter in the
    wet, on snow and off the road), rain, metal scraping along the ground, burning wreckage.
  - Events: a crash is a sudden change in a vehicle's velocity or beams snapping, and bigger hits
    sound lower and longer. Also glass, explosions, walls breached, buildings collapsing, trees
    snapping, splashes, rotor strikes, and the ducks.
  - Slow motion drops everything an octave. **Z** turns sound off.
- **Integration**: semi-implicit Euler at 1200 Hz fixed substeps. Each beam's stiffness and
  damping is limited by the masses it connects, which keeps the explicit integrator stable.
