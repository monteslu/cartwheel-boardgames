# Match simulation and gallery checks

Use a Cartwheel source checkout with CPU simulation and the game's declared gate fields. The engine builds the project with its own dependencies. The engine version bundled in an older SDK may lack these tools.

```sh
engine=$(realpath ../cartwheel-engine)
build=$engine/build/boardgame-tests
cmake -G Ninja -S "$engine" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCW_ENGINE_ONLY=ON -DCW_PROJECT_DIR="$PWD" -DCW_NATIVE_DAWN="$engine/deps/native-dawn"
CMAKE_BUILD_PARALLEL_LEVEL=4 node tests/simulation.mjs "$engine" "$build"
```

The test runs the CPU match gate for each playable game twice. It checks the expected state and compares selected fields. The component demo requires rendering. Add a final argument of `250` for 250 seeds each in Lampline, Atlas March, Hoardwake and Crokinole. Each seed is replayed in a separate process. Read failures and completion counts in out/simulation. Equal outcomes across seeds are possible when a CPU chooses the same actions.

For a CPU versus rendered comparison, build the extra interactive targets and run the engine's parity test in a graphics test environment.

```sh
project=$PWD
cmake --build "$build" --target lampline atlasmarch crokinole
cd "$engine"
node tests/simulation-parity.mjs "$project" "$build" lampline-newcomer atlasmarch-newcomer hoardwake-cpu-game crokinole-idle
```

## Gallery

From the boardgames checkout, run `python3 -B tests/gallery.py ../cartwheel-engine` with NumPy and Pillow. The test checks the two sets of full-resolution WebPs, then compares each map's recorded plate bounds with the expected names from games/lampline/data/maps.json. Inspect out/gallery-audit.json for the exact region and suspected issue. In a graphics test environment, `node tests/gallery-layout.mjs ../cartwheel-engine` checks browser layout at three viewport sizes. Native view must show one image pixel per device pixel.

Refresh the geometry together with its capture. For example, `node scripts/gallery-shots.mjs maps 4` outputs both 4.png and 4.json to out/finish/maps from the same loaded session. Review the capture, copy the matching JSON to tests/gallery/4.json, then run `node scripts/finish-gallery.mjs maps/4`. The game command `city_labels` returns the snapped rectangles and marker coordinates from the most recent HUD pass. Re-run the checks after export. The geometry files describe this gallery camera only.

Inspect material-specific controls at native resolution with `tests/rosewindow-dice-look.mjs`, `tests/cinderrun-cars.mjs` and `tests/sunpeaktrail-look.mjs --controls`. Pass `--gpu gl,webgpu` to each. Run `tests/finish.mjs` once per renderer to compare the lighting pass with the same paused table and a second unlit control. The image statistics are review aids. Keep the gameplay, colour, visibility and contrast gates in the normal release suite.
