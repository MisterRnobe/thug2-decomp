set -eu
d=$1; shift
for c in "$@"; do
 mkdir -p "$d/check-$c"
 ln -sf "$d/run/$c.map" "$d/check-$c/tour.map"
 "$d/bin/check" "$d/check-$c" "$c" "$d/prep/$c.log"
done
