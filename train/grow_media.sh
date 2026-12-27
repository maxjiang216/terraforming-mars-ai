#!/bin/sh
runs wait combos-2 > /dev/null 2>&1
runs wait grow-sci > /dev/null 2>&1
exec python3 train/grow.py media all "Media Group:1,Optimal Aerobraking:1"
