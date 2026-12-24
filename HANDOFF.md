# Handoff

## 2026-12-24: BUGS/TODO loop finished

### State

- Branch `main`, last commit 50f9035, pushed (before the commit that added this file).
- The `/loop` over `BUGS` and `TODO.md` is stopped: what remains is blocked or
  needs a decision.
- Claude Code transcript:
  `~/.claude/projects/-home-roman-Sources-qjs-opencv/6363abb3-d499-4a02-b563-37ffe103ddb5.jsonl`

### Build and test

```bash
make -C build/x86_64-linux-gnu -j8                      # OpenCV 5.0.0, Debug
for f in tests/unittests/test_*.js tests/test_aruco.js; do
  QUICKJS_MODULE_PATH=build/x86_64-linux-gnu qjsm "$f"
done

cmake -S . -B <scratch> -DOpenCV_DIR=/opt/opencv-4.13.0-x86_64/lib/cmake/opencv4
```

### OpenCV versions

| Version | Checked |
|---|---|
| 5.0, 4.13 | build, unit tests, `test_aruco.js` pass |
| 4.11 | compiles, symbols resolve; does not load here (host lacks its ffmpeg libraries) |
| 4.7 | as 4.11; needs `-DUSE_BARCODE=OFF` |
| 4.8, 4.9, 4.10, 4.12 | `g++ -fsyntax-only` on js_dnn, js_aruco, js_cv, js_ximgproc only |

Version guards use `JS_CV_SINCE(major, minor)` from `include/jsbindings.hpp`.
SAM models in `tools/opencv-imgproc.js` need OpenCV 5.

To syntax-check a release without building it: `git archive` the include trees
of `~/Sources/opencv` and `~/Sources/opencv_contrib` at the tag, add
`opencv_modules.hpp` and `cvconfig.h` from an installed 4.x, and compile with
the flags from a build's `flags.make`.

### Behaviour changes made

- drawing defaults changed
- `UMat.empty()` and `isContinuous()` are methods
- `KeyPoint` constructor argument order
- `Mat.ucharPtr(row, col)` and its `char`/`short`/`ushort`/`int`/`float`/`double`
  siblings return that element's channels only (`col` was ignored before)
- `opencv-imgproc clip` fills with the `nonzero` rule by default
- CMake target is `qjs-opencv`; Emscripten builds are static only

`plot-cv` (`/mnt/data/Projects/plot-cv`) was searched for `empty`,
`isContinuous`, `KeyPoint` and `Ptr`: nothing breaks. Not checked for the new
drawing defaults.

### Not verified

- cross builds (MinGW, Android, Emscripten) since the CMake change
- `DnnSuperResImpl` inference (no TensorFlow `.pb` model on disk)
- an OpenCV build with the min profile (`stitching`, `dnn_superres`)

### Open

Blocked or not started (details in `TODO.md`):

- font tool stages (agree on stage 0 first), page dewarping (needs a DNN
  model), trainable pipeline evaluator, `os.Worker` termination (C level, other
  repo), `CascadeClassifier` (condition not met), contrail ML (no data)
- Pi, phone, camera and aarch64 checks; full OpenCV builds; no-quickjs
  configure on Termux; libcamera version range

Needs a decision:

- tool-registry registration, gh-pages publishing
- `tools/flower-detect.js` is untracked: commit it or not, HEIC fallback,
  zero-shot prompts, threshold

Elsewhere:

- `~/Sources/rsenn/skills` has uncommitted edits to
  `quickjs-native-bindings/cmake.md` and its `ChangeLog` (other changes there
  are not from this session)

### Rules that applied

- stage explicit paths, never `git add -A`; no `Co-Authored-By` trailer
- never push `plot-cv`
