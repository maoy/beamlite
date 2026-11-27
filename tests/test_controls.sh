#!/bin/bash
# Press keys in a scripted game and check what they did. Opens game windows, so it needs a display:
# make test-controls. Frames are 1/120 s; key numbers are raylib's (letters and digits are ASCII).
cd "$(dirname "$0")/.." || exit 1
[ -x ./beamlite ] || { echo "build the game first (make)"; exit 1; }
command -v caffeinate >/dev/null && caffeinate -u -t 1
ENTER=257 ESC=256 TAB=258 RIGHT=262 DOWN=264 F2=291 SPACE=32 SHIFT=340
A=65 B=66 C=67 F=70 G=71 H=72 I=73 J=74 K=75 L=76 M=77 N=78 O=79 P=80 Q=81 R=82 S=83 T=84 V=86 W=87 X=88 Z=90
checks=0; failed=0

# run <frames> <state frames> <keys> [VAR=value...]: play, keeping the state lines
run() {
    local frames=$1 states=$2 keys=$3; shift 3
    OUT=$(env BEAMLITE_PROF=600 BEAMLITE_PROF_FRAMES="$frames" BEAMLITE_PROF_CRASH=0,99,0,0 BEAMLITE_STATE="$states" BEAMLITE_KEYS="$keys" "$@" \
          caffeinate -dis ./beamlite 2>/dev/null | grep '^state ')
}
# val <frame> <name>
val() { echo "$OUT" | grep "^state frame=$1 " | tr ' ' '\n' | grep "^$2=" | cut -d= -f2; }
# expect <what> <awk condition, a value written as frame:name>
expect() {
    local what=$1 cond=$2 prog ref x args=""
    checks=$((checks + 1))
    prog=$(echo "$cond" | sed -E 's/([0-9]+):([a-z]+)/v\1_\2/g')
    for ref in $(echo "$cond" | grep -oE '[0-9]+:[a-z]+' | sort -u); do
        x=$(val "${ref%:*}" "${ref#*:}")
        [ -n "$x" ] || { echo "FAIL: $what (no state for $ref)"; failed=$((failed + 1)); return; }
        args="$args -v v${ref%:*}_${ref#*:}=$x"
    done
    awk $args "BEGIN { exit !($prog) }" || { echo "FAIL: $what   [$cond   with$(echo "$args" | sed 's/ -v v/ /g')]"; failed=$((failed + 1)); }
}

echo "controls: switches"
run 400 2,12,22,32,42,52,62,72,82,92,102,112,122,132,142,152,162,172,182,192,202 \
    10:$B,20:$C,30:$P,40:$P,50:$T,60:$H,70:$F2,80:$O,90:$L,100:$J,110:$J,120:$X,130:$N,140:$Z,150:$Z,160:$B,170:$C,180:$T,190:$J
expect "B turns the beam view on and off"        "2:beam == 0 && 12:beam == 1 && 162:beam == 0"
expect "C changes camera and back"               "12:cam == 0 && 22:cam == 1 && 172:cam == 0"
expect "P pauses and resumes"                    "32:paused == 1 && 42:paused == 0"
expect "T slows time and back"                   "52:slow == 1 && 182:slow == 0"
expect "H toggles the help"                      "62:help != 52:help"
expect "F2 turns the shadows off"                "62:fancy == 1 && 72:fancy == 0"
expect "O steps the weather"                     "82:weather == (72:weather + 1) % 4"
expect "L changes the lighting"                  "92:light != 82:light"
expect "J turns traffic off and on"              "92:traffic == 1 && 102:traffic == 0 && 102:cars < 92:cars && 112:traffic == 1 && 112:cars > 102:cars"
expect "X clears the other vehicles"             "122:cars == 1 && 122:traffic == 0"
expect "N parks a truck ahead"                   "132:cars == 122:cars + 1"
expect "Z mutes and unmutes"                     "142:muted == 1 && 152:muted == 0"

echo "controls: driving"
run 800 5,200,212,320,330,420,520,700,720 \
    10:$W:180,210:$P,220:$W:100,325:$P,340:$S:70,430:$W:80,430:$A:80,710:$R
expect "W drives forward"                        "200:x > 5:x + 3 && 200:kmh > 15"
expect "nothing moves while paused"              "320:paused == 1 && 320:x == 212:x && 320:z == 212:z"
expect "S brakes"                                "420:kmh < 330:kmh"
expect "A steers"                                "(520:hdg - 420:hdg)^2 > 25"
expect "R goes back to the start"                "(720:x - 5:x)^2 + (720:z - 5:z)^2 < 4"

echo "controls: menus"
run 600 5,15,25,45,62,72,92,112,122,132,142,152,172,182,192,212,232,252 \
    10:$M,20:$ESC,30:$M,35:$DOWN,40:$DOWN,60:$ENTER,70:$M,90:53,110:$V,120:$RIGHT,130:$RIGHT,140:$ENTER,170:$V,175:$RIGHT,180:$ESC,190:$V,195:$RIGHT,200:$ENTER,230:$I,250:$I
expect "M opens the teleport menu, Esc closes it" "15:teleport == 1 && 25:teleport == 0 && (25:x - 5:x)^2 < 4"
expect "arrows and Enter teleport to Times Square" "62:teleport == 0 && 62:x > 880 && 62:x < 920"
expect "a number key teleports to the airport"    "92:teleport == 0 && 92:x < -1950 && 92:x > -2050"
expect "V and Enter change the vehicle"           "112:picker == 1 && 142:picker == 0 && 142:vehicle == (112:vehicle + 2) % 4"
expect "Esc leaves the picker without changing"   "182:picker == 0 && 182:vehicle == 142:vehicle"
expect "I runs the police siren"                  "212:vehicle == 3 && 212:siren == 0 && 232:siren == 1 && 252:siren == 0"

echo "controls: on foot"
run 500 5,40,200,300,320 30:$F,60:$W:100,170:$S:100,290:$F
expect "F gets out of the car"                    "5:foot == 0 && 40:foot == 1"
expect "W walks"                                  "(200:x - 40:x)^2 + (200:z - 40:z)^2 > 1"
expect "F beside the car gets back in"            "320:foot == 0"

echo "controls: flying"
run 600 5,20,100,122,142,162,200 10:$TAB,30:$SHIFT:60,110:$G,130:$G,150:$TAB,180:$TAB BEAMLITE_MAP=2
expect "Tab takes the airliner"                   "5:flying == 0 && 20:flying == 1"
expect "Shift opens the throttle"                 "100:throttle > 20:throttle + 0.15"
expect "G steps the flaps"                        "122:flaps != 100:flaps && 142:flaps != 122:flaps"
expect "Tab moves on to the helicopter, then back to the car" "162:flying == 2 && 200:flying == 0"

echo "controls: $checks checks, $failed failed"
[ "$failed" = 0 ]
