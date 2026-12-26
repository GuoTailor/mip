#!/bin/bash
cd /root/fixboot_v4/rd
grep -rl "init_user0_fail" . 2>/dev/null | head
grep -rl "prompt_and_wipe_data" . 2>/dev/null | head
