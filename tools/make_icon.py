#!/usr/bin/env python3
"""make_icon.py [icon.png] - draws FruitWeather's home icon (art.home) at 512 x 512."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import art
art.home().resize((512, 512)).save(sys.argv[1] if len(sys.argv) > 1 else 'icon.png')
