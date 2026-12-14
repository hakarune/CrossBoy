#!/bin/sh
# CrossRetro's merge guard: what the fork removed stays removed, and no code
# calls the upstream author's servers. Run after every upstream merge; the
# gate runs it too. The list and the reasons: removed.txt and UPDATING.md.
#
#   host-tests/forkguard/run.sh
set -e
cd "$(dirname "$0")"
python3 check_forkguard.py
