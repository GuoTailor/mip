#!/bin/bash
cd /e/hackios/mars-data
export MSYS_NO_PATHCONV=1
timeout 20 fastboot -s xnuloader stage userland-payload.bin 2>&1 | tail -2
timeout 10 fastboot -s xnuloader oem run 2>&1 | tail -1
RES=""
for i in $(seq 1 60); do
  RES=$(timeout 5 fastboot -s xnuloader getvar result 2>&1 | tr -d '\r' | head -1)
  case "$RES" in
    *running*) sleep 2 ;;
    *returned*) break ;;
    *) sleep 2 ;;
  esac
done
echo "result: $RES"
timeout 10 fastboot -s xnuloader oem log 2>&1 | tail -1
timeout 10 fastboot -s xnuloader get_staged loader-log.txt 2>&1 | tail -1
tail -4 loader-log.txt
LINE=$(grep -a "kernel returned: log at" loader-log.txt | tail -1)
echo "kline: $LINE"
if [ -n "$LINE" ]; then
  PA=$(echo "$LINE" | sed 's/.*log at //; s/,.*//')
  LEN=$(echo "$LINE" | sed 's/.*, //; s/ bytes.*//')
  HEX=$(printf '%x' "$LEN")
  timeout 10 fastboot -s xnuloader oem stage "$PA" "$HEX" 2>&1 | tail -1
  timeout 10 fastboot -s xnuloader get_staged kernel-log-new.txt 2>&1 | tail -1
  ls -l kernel-log-new.txt
fi
