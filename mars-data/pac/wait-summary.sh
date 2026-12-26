#!/bin/bash
while [ ! -f "$HOME/pacwork/dscwork-huge/summary.json" ]; do sleep 5; done
tail -16 "$HOME/pacwork/prove-huge-resume.log"
