# GPU-Accelerated Real-Time Cloth Simulation (OpenGL Compute Shaders)

Computer Graphics (BCS515A) mini project, Team 5: Mohamed Ali (1RF24CS106), Mikul Swamy (1RF24CS103).

A 3D cloth simulator in C++17 / OpenGL 4.3. The physics runs on the GPU in compute shaders:
- Verlet integration
- gusty wind
- 12 constraints per particle (structural, shear, bend), solved with a race-free Jacobi solver
- sphere and floor collision with friction

The same algorithm is also implemented on the CPU, so the two can be compared for speed and accuracy.

![drape](docs/figures/drape.png)

## What's in the repository

| Path | Contents |
|---|---|
| `src/` | C++ source: window/input (`main.cpp`), GPU solver, CPU solver, renderer, benchmark |
| `shaders/` | GLSL: 3 compute shaders (integrate, constraints, normals) + render shaders |
| `docs/paper/paper.pdf` | IEEE-format paper (LaTeX source `paper.tex`) |
| `docs/report/report.pdf` | Mini-project report in the RVITM/VTU format (LaTeX source `report.tex`) |
| `docs/meta.tex` | Names, USNs, guide, college: **edit the guide name/designation here** |
| `docs/figures/` | Screenshots and benchmark graphs used by the documents |
| `results/benchmark.csv` | Benchmark output |
| `tools/make_results.py` | Turns a benchmark CSV into graphs and the LaTeX results table |

## Build

You need CMake 3.14+ and a C++17 compiler. GLFW and GLM are downloaded automatically if they aren't installed.

**Windows (Visual Studio 2019+):**
```bash
cmake -S . -B build
cmake --build build --config Release
build\Release\clothsim.exe
```

**Linux:**
```bash
sudo apt install build-essential cmake libglfw3-dev libglm-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/clothsim
```

If OpenGL 4.3 isn't available (for example on macOS), the program falls back to the CPU solver automatically.

## Controls

| Key | Action |
|---|---|
| Mouse drag / scroll | Rotate / zoom camera |
| `1` `2` `3` | Flag, curtain, drape scene |
| `G` | Switch GPU ↔ CPU solver |
| `T` | CPU solver: 1 thread ↔ all threads |
| `[` `]` | Halve / double resolution |
| `W`, `+`, `-` | Wind on/off, wind speed |
| Arrows, PgUp/PgDn | Move the sphere |
| `P` | Release pinned particles |
| `R`, Space | Reset, pause |
| `F`, `C` | Wireframe, screenshot |
| `H`, Esc | Help, quit |

Run `clothsim --help` for the command-line options: scene, resolution, sub-steps, iterations, scripted screenshots.

## Benchmark: re-run this on your own laptop

The numbers currently in the paper and report were measured in a cloud container that has **no real GPU**. Its "GPU" is Mesa llvmpipe, a software renderer that runs on the CPU. The documents say this automatically. On a real graphics card the GPU solver will be much faster. To get your own numbers:

```bash
./build/clothsim --benchmark results/benchmark.csv
python3 tools/make_results.py results/benchmark.csv   # needs: pip install matplotlib
```

Then recompile the documents. Every number, table and graph updates, and the software-renderer note disappears.

## Build the documents

```bash
cd docs/paper && pdflatex paper && bibtex paper && pdflatex paper && pdflatex paper
```

```bash
cd docs/report && pdflatex report && pdflatex report
```

Or upload the whole `docs/` folder to Overleaf and compile `paper/paper.tex` or `report/report.tex`.
