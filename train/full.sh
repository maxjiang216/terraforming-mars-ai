#!/bin/sh
# Full-width run, see train/full.py. ONLY when the user is away, nothing beside it (memory).
exec .venv/bin/python train/full.py "$@"
