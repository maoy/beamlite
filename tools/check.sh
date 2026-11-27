#!/bin/bash
# Checks that a change which should not alter behaviour really doesn't.
#   tools/check.sh save     record the current build's test output, scripted-run output and screenshots
#   tools/check.sh          build, rerun everything and compare with what was saved
#   tools/check.sh quick    build and headless tests only
# Results live in build/check/ (not in git: floating point and the GPU are machine-specific).
# It opens game windows for a minute or two; leave them alone.
cd "$(dirname "$0")/.." || exit 1
# A sleeping display opens no windows: keep it awake while this runs.
if [ -z "$BEAMLITE_AWAKE" ] && command -v caffeinate >/dev/null; then caffeinate -u -t 2; BEAMLITE_AWAKE=1 exec caffeinate -dis "$0" "$@"; fi
MODE=${1:-compare}
OUT=build/check/$([ "$MODE" = save ] && echo base || echo new)
mkdir -p "$OUT"; rm -f "$OUT"/*
OUT=$(cd "$OUT" && pwd)

make -j8 2>&1 | grep -E "error|warning:|undefined" && { echo "BUILD NOT CLEAN"; exit 1; }
[ -x ./beamlite ] || { echo "BUILD FAILED"; exit 1; }
make -s build/test_physics build/test_world build/test_audio build/pngdiff 2>&1 | grep -E "error|warning:" && exit 1
for t in test_world test_physics test_audio; do
    (cd build && ./$t > "$OUT/$t.txt" 2>"$OUT/../$t.err") || { echo "$t FAILED"; grep FAIL "$OUT/$t.txt"; [ "$MODE" = save ] || exit 1; }
done

if [ "$MODE" != quick ]; then
    if [ "$MODE" != save ]; then
        make -s test-render || { echo "RENDER TEST FAILED"; exit 1; }
        make -s test-controls || { echo "CONTROLS TEST FAILED"; exit 1; }
    fi
    # run <name> <frames> <shot frames> VAR=value...
    run() {
        local name=$1 frames=$2 shots=$3; shift 3
        env "$@" BEAMLITE_PROF=600 BEAMLITE_PROF_FRAMES="$frames" BEAMLITE_SHOT="$OUT/$name" BEAMLITE_SHOT_FRAMES="$shots" ./beamlite 2>/dev/null |
            grep -vE "^(INFO|WARNING|DEBUG|display|\[ground\]|\[airborne\]|substeps only)|ms +[0-9.]+%" > "$OUT/$name.txt"
    }
    run town      200 120,200 BEAMLITE_MAP=0 BEAMLITE_PROF_DAY=1 BEAMLITE_WEATHER=0
    run town_snow 150 150     BEAMLITE_MAP=0 BEAMLITE_PROF_DAY=1 BEAMLITE_WEATHER=3
    run town_air  140 140     BEAMLITE_MAP=0 BEAMLITE_PROF_DAY=1 BEAMLITE_WEATHER=0 BEAMLITE_NOHUD=1 BEAMLITE_CAM=-85,62,-60,5,0,72
    run ny_rain   180 180     BEAMLITE_MAP=1 BEAMLITE_WEATHER=2
    run ny_air    140 140     BEAMLITE_MAP=1 BEAMLITE_NOHUD=1 BEAMLITE_CAM=2210,170,-120,2400,40,110
    run airport   140 140     BEAMLITE_MAP=2 BEAMLITE_PROF_DAY=1 BEAMLITE_WEATHER=0
    run airport_a 140 140     BEAMLITE_MAP=2 BEAMLITE_PROF_DAY=1 BEAMLITE_WEATHER=0 BEAMLITE_NOHUD=1 BEAMLITE_CAM=-1960,110,360,-1200,0,-200
    run lga       140 140     BEAMLITE_MAP=3 BEAMLITE_WEATHER=1
    run lga_day   140 140     BEAMLITE_MAP=3 BEAMLITE_PROF_DAY=1 BEAMLITE_WEATHER=0 BEAMLITE_CAM_SIDE=30,22,-25
    run crash     420 90,130,420 BEAMLITE_PROF_CRASH=1,3,2,130
    run crash_h   300 100,300 BEAMLITE_PROF_CRASH=0,0,0,110
    run lamp      240 150,240 BEAMLITE_MAP=0 BEAMLITE_DRIVE=0,2,8.0,0,80 BEAMLITE_GAS=1
    run fly       1500 600,1500 BEAMLITE_PROF_FLY=1 BEAMLITE_PROF_DAY=1 BEAMLITE_WEATHER=0
    run heli      1500 900,1500 BEAMLITE_PROF_HELI=1
    run foot      600 200,600 BEAMLITE_FOOT=1 BEAMLITE_PROF_DAY=1
    run foot_in   400 60,400  BEAMLITE_FKEY=30,200 BEAMLITE_PROF_CRASH=0,99,0,0
    run police    700 300,700 BEAMLITE_MAP=0 BEAMLITE_DRIVE=3,-60,3.5,0,50 BEAMLITE_SIREN=1
    run wanted    500 500     BEAMLITE_MAP=0 BEAMLITE_WANTED=1
    run teleport  60  60      BEAMLITE_TELEMENU=1
    run sound     700 700     BEAMLITE_PROF_SOUND=mute BEAMLITE_PROF_CRASH=0,0,0,110
    # drive and flip every switch: W A D Space, B C T P H F2 K G Z I N Q J X U L O R
    run keys_car  900 200,420,640,880 BEAMLITE_PROF_CRASH=0,99,0,0 BEAMLITE_MAP=0 BEAMLITE_KEYS=5:87:150,40:65:30,90:68:30,160:32:20,185:66,200:66:1,201:66,230:67,260:67,270:84,300:84,310:80,330:80,340:72,350:72,360:291,380:291,390:75,400:71,410:90,420:73,430:78,470:81,480:74,500:74,520:88,530:85,540:76,600:76,610:79,650:79,690:79,730:79,760:78,800:82,820:83:60
    # the airliner (throttle, flaps, stick), the helicopter, back to the car, then aircraft reset
    run keys_fly  900 300,600,880 BEAMLITE_PROF_CRASH=0,99,0,0 BEAMLITE_MAP=2 BEAMLITE_KEYS=10:258,20:340:200,30:71,60:71,230:83:40,280:65:30,320:68:30,350:69:20,380:82,400:258,420:340:150,600:87:40,660:65:30,700:81:30,750:82,800:258,820:87:60
    # teleport menu, vehicle picker, getting out, walking, getting back in
    run keys_menu 900 60,200,420,880 BEAMLITE_PROF_CRASH=0,99,0,0 BEAMLITE_KEYS=20:77,40:264,50:264,70:257,100:86,120:262,130:262,150:257,180:86,190:256,200:70,230:87:80,320:65:30,360:32,400:340:60,401:87:60,480:67,520:67,560:83:60,640:70,700:70,720:89,740:77,760:51,800:87:90
    env BEAMLITE_FE_SHOT="$OUT/fe" BEAMLITE_FE_SEL=1 ./beamlite >/dev/null 2>&1
    env BEAMLITE_FE_SHOT="$OUT/fe_d" BEAMLITE_FE_SEL=2 BEAMLITE_FE_DUCKS=1 ./beamlite >/dev/null 2>&1
fi

if [ "$MODE" = save ]; then echo "saved $(ls "$OUT" | wc -l | tr -d ' ') results in build/check/base"; exit 0; fi
BASE=build/check/base; bad=0; n=0
for f in "$OUT"/*; do
    n=$((n + 1))
    if [ ! -f "$BASE/$(basename "$f")" ]; then echo "NEW      $(basename "$f")"; bad=1
    elif ! cmp -s "$f" "$BASE/$(basename "$f")"; then
        case "$f" in
            *.png) why=$(build/pngdiff "$BASE/$(basename "$f")" "$f") || { echo "DIFFERS  $(basename "$f"): $why"; bad=1; } ;;
            *) echo "DIFFERS  $(basename "$f")"; bad=1 ;;
        esac
    fi
done
if [ "$MODE" != quick ]; then
    for f in "$BASE"/*; do [ -f "$OUT/$(basename "$f")" ] || { echo "MISSING  $(basename "$f")"; bad=1; }; done
fi
[ $bad = 0 ] && echo "SAME: all $n results match" || echo "CHECK FAILED"
exit $bad
