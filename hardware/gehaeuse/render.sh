#!/bin/sh
# render.sh <variante> <teil> <bild.png> [kamera]
xvfb-run -a -s "-screen 0 1600x1200x24" openscad -o "$3" --imgsize=1400,1050 --viewall --autocenter \
  --camera=${4:-0,0,0,62,0,28,0} --colorscheme=Tomorrow -D "teil=\"$2\"" "gehaeuse_$1.scad" 2>&1 | grep -i "warn\|error"
exit 0
