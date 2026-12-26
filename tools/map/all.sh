#!/bin/bash
# the whole map again: ./all.sh [first stage] [area=...]
cd /home/user/greece/src; S=${1:-mend}; on=0
for s in mend toll prof cross lanes room clear cut parks areas lines poi "ferry x" "pack $2"; do
  [ "${s%% *}" = "$S" ] && on=1; [ $on = 1 ] || continue
  n=${s%% *}; a=${s#$n}; t=$SECONDS; if ! python3 $n.py $a > ../log/$n.txt 2>&1; then echo "$n FAILED: $(tail -3 ../log/$n.txt)"; exit 1; fi; echo "$n $((SECONDS-t)) s: $(tail -1 ../log/$n.txt | cut -c1-150)"
done
echo done
