# Testing

| What | Command |
|---|---|
| Firmware unit tests (host) | `cd firmware && pio test -e native` |
| Sled Python tests | `python3 -m unittest discover -s sled/tests -v` |
| Shared protocol copy matches | `python3 tools/sync_shared.py --check` |
| Test vectors up to date | `python3 tools/gen_vectors.py && git diff --exit-code` |
| Every state renders | `cd firmware && .pio/build/sim/program --shots shots`, and `--face sentence`, `traces` or `ember` for the others |
| Long random run | `SS_FUZZ=100` before the unit tests |

The state run prepares 120 situations (no GPS, no card, a friend in trouble, a silent radio and so on), writes one picture each, and fails if a screen is the wrong one, text is under 17 px or runs off the edge, or a touch area is under 44 px. Add part of a name to render only matching states.

Test vectors in `tests/vectors/` are generated from the Python reference implementations and shared by the firmware and sled tests. Regenerate them with `tools/gen_vectors.py` rather than editing them.
