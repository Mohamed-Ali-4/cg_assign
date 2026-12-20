// make_report_docx.js - builds docs/word/report.docx (editable Word version of the report).
//
//   node docs/word/make_report_docx.js [pageNumbersJson]
//
// Benchmark numbers are read from results/benchmark.csv, so re-running the benchmark and
// this script keeps the Word file in step with the PDF report.
const fs = require("fs");
const path = require("path");
const {
  Document, Packer, Paragraph, TextRun, ImageRun, Table, TableRow, TableCell, WidthType,
  AlignmentType, BorderStyle, LevelFormat, PageBreak, Footer, PageNumber, ShadingType,
  VerticalAlign, HeadingLevel, PageBorderDisplay, PageBorderOffsetFrom,
} = require("docx");

const ROOT = path.resolve(__dirname, "..", "..");
const FIG = path.join(ROOT, "docs", "figures");
const DIA = path.join(__dirname, "diagrams");
const FONT = "Times New Roman";
const RED = "C00000";

// ------------------------------------------------------------------ data
const meta = {};
const rows = [];
for (const line of fs.readFileSync(path.join(ROOT, "results", "benchmark.csv"), "utf8").split(/\r?\n/)) {
  if (!line.trim()) continue;
  if (line.startsWith("#")) { const [k, v] = line.slice(1).trim().split("="); meta[k] = v; continue; }
  if (line.startsWith("solver,")) continue;
  const [solver, n, particles, ms] = line.split(",");
  rows.push({ solver, n: +n, particles: +particles, ms: +ms });
}
const solvers = [...new Set(rows.map(r => r.solver))];
const sizes = [...new Set(rows.map(r => r.n))].sort((a, b) => a - b);
const ms = (s, n) => rows.find(r => r.solver === s && r.n === n).ms;
const base = solvers[0];
const gpu = solvers.find(s => s.startsWith("GPU")) || solvers[solvers.length - 1];
const cpuMT = solvers.find(s => s.includes("threads"));
const big = sizes[sizes.length - 1];
const fmtInt = x => x.toLocaleString("en-US");
const B = {
  renderer: meta.renderer || "unknown",
  soft: /llvmpipe|softpipe|swiftshader|software/i.test(meta.renderer || ""),
  threads: meta.cpu_threads || "?",
  maxN: big,
  maxParticles: fmtInt(big * big),
  speedup: (ms(base, big) / ms(gpu, big)).toFixed(1),
  speedupMT: cpuMT ? (ms(cpuMT, big) / ms(gpu, big)).toFixed(1) : "?",
  gpuMs: ms(gpu, big).toFixed(1),
  cpuMs: ms(base, big).toFixed(1),
  diff1: (() => { const [m, e] = (+meta.diff_1_frame_m).toExponential(1).split("e"); return `${m} × 10${sup(e)}`; })(),
  strainCpu: (+meta.strain_cpu_pct).toFixed(2),
  strainGpu: (+meta.strain_gpu_pct).toFixed(2),
};
const rt = sizes.filter(n => ms(gpu, n) <= 16.67);
B.realtime = rt.length ? `${rt[rt.length - 1]} × ${rt[rt.length - 1]}` : "none of the tested sizes";
function sup(e) {
  const map = { "-": "⁻", "+": "", 0: "⁰", 1: "¹", 2: "²", 3: "³", 4: "⁴", 5: "⁵", 6: "⁶", 7: "⁷", 8: "⁸", 9: "⁹" };
  return String(+e).split("").map(c => map[c]).join("");
}
const pages = process.argv[2] ? JSON.parse(fs.readFileSync(process.argv[2], "utf8")) : {};

// ------------------------------------------------------------------ helpers
// inline markup: **bold**, *italic*, `code`
function runs(text, base = {}) {
  const out = [];
  const re = /(\*\*[^*]+\*\*|\*[^*]+\*|`[^`]+`)/g;
  let last = 0, m;
  while ((m = re.exec(text))) {
    if (m.index > last) out.push(new TextRun({ text: text.slice(last, m.index), ...base }));
    const t = m[0];
    if (t.startsWith("**")) out.push(new TextRun({ text: t.slice(2, -2), bold: true, ...base }));
    else if (t.startsWith("`")) out.push(new TextRun({ text: t.slice(1, -1), font: "Consolas", size: 21, ...base }));
    else out.push(new TextRun({ text: t.slice(1, -1), italics: true, ...base }));
    last = m.index + t.length;
  }
  if (last < text.length) out.push(new TextRun({ text: text.slice(last), ...base }));
  return out;
}
const P = (text, opts = {}) => new Paragraph({
  alignment: AlignmentType.JUSTIFIED, spacing: { after: 120, line: 360 }, ...opts, children: runs(text),
});
const C = (text, runOpts = {}, opts = {}) => new Paragraph({
  alignment: AlignmentType.CENTER, spacing: { after: 0, line: 340 }, ...opts, children: runs(text, runOpts),
});
const EQ = text => new Paragraph({
  alignment: AlignmentType.CENTER, spacing: { before: 60, after: 120, line: 360 },
  children: [new TextRun({ text, italics: true })],
});
const bullet = text => new Paragraph({
  numbering: { reference: "bullets", level: 0 }, alignment: AlignmentType.JUSTIFIED,
  spacing: { after: 80, line: 360 }, children: runs(text),
});
const H2 = text => new Paragraph({ heading: HeadingLevel.HEADING_2, children: [new TextRun(text)] });
const H3 = text => new Paragraph({ heading: HeadingLevel.HEADING_3, children: [new TextRun(text)] });
function chapter(num, title) {
  return [
    new Paragraph({ heading: HeadingLevel.HEADING_1, pageBreakBefore: true, spacing: { before: 0, after: 0 },
      children: [new TextRun(`CHAPTER ${num}`)] }),
    new Paragraph({ heading: HeadingLevel.HEADING_1, spacing: { before: 0, after: 240 },
      children: [new TextRun(title.toUpperCase())] }),
  ];
}
let figNo = {}, tabNo = {};
function caption(kind, chap, text) {
  const store = kind === "Fig." ? figNo : tabNo;
  store[chap] = (store[chap] || 0) + 1;
  return new Paragraph({
    alignment: AlignmentType.CENTER, spacing: { before: 60, after: 240 },
    children: [new TextRun({ text: `${kind} ${chap}.${store[chap]}  ${text}`, italics: true, size: 21 })],
  });
}
function pngSize(file) {
  const b = fs.readFileSync(file);
  return { w: b.readUInt32BE(16), h: b.readUInt32BE(20) };
}
function image(file, widthInch) {
  const { w, h } = pngSize(file);
  const width = Math.round(widthInch * 96);
  return new Paragraph({
    alignment: AlignmentType.CENTER, spacing: { before: 120, after: 0 }, keepNext: true,
    children: [new ImageRun({ type: "png", data: fs.readFileSync(file),
      transformation: { width, height: Math.round(width * h / w) } })],
  });
}
const figure = (file, widthInch, chap, text) => [image(file, widthInch), caption("Fig.", chap, text)];
function imageRow(files, labels, totalInch) {
  const each = totalInch / files.length;
  const kids = [];
  files.forEach((f, i) => {
    const { w, h } = pngSize(f);
    const width = Math.round(each * 96) - 4;
    kids.push(new ImageRun({ type: "png", data: fs.readFileSync(f), transformation: { width, height: Math.round(width * h / w) } }));
    if (i < files.length - 1) kids.push(new TextRun("  "));
  });
  return [
    new Paragraph({ alignment: AlignmentType.CENTER, spacing: { before: 120, after: 0 }, keepNext: true, children: kids }),
    new Paragraph({ alignment: AlignmentType.CENTER, spacing: { after: 0 }, keepNext: true,
      children: [new TextRun({ text: labels.join("                         "), italics: true, size: 20 })] }),
  ];
}

const border = { style: BorderStyle.SINGLE, size: 4, color: "000000" };
const borders = { top: border, bottom: border, left: border, right: border };
// Grid table like the department template. widths in DXA (1440 = 1 inch)
function table(headers, body, widths, align) {
  const total = widths.reduce((a, b) => a + b, 0);
  const cell = (text, i, header) => new TableCell({
    borders, width: { size: widths[i], type: WidthType.DXA }, verticalAlign: VerticalAlign.CENTER,
    margins: { top: 30, bottom: 30, left: 90, right: 90 },
    children: [new Paragraph({
      alignment: header ? AlignmentType.CENTER : (align ? align[i] : AlignmentType.LEFT),
      spacing: { after: 0, line: 240 },
      children: runs(text, { bold: header || undefined, size: 22 }),
    })],
  });
  return new Table({
    width: { size: total, type: WidthType.DXA }, columnWidths: widths, alignment: AlignmentType.CENTER,
    rows: [
      new TableRow({ tableHeader: true, children: headers.map((h, i) => cell(h, i, true)) }),
      ...body.map(r => new TableRow({ children: r.map((t, i) => cell(t, i, false)) })),
    ],
  });
}
const CEN = AlignmentType.CENTER, LEFT = AlignmentType.LEFT;
function code(lines) {
  return lines.map((l, i) => new Paragraph({
    spacing: { after: 0, line: 240 }, keepLines: true, keepNext: i < lines.length - 1,
    shading: { type: ShadingType.CLEAR, fill: "F3F3F3", color: "auto" },
    indent: { left: 200, right: 200 },
    children: [new TextRun({ text: l || " ", font: "Consolas", size: 17 })],
  }));
}

// ------------------------------------------------------------------ cover page
const cover = [
  C("VISVESVARAYA TECHNOLOGICAL UNIVERSITY", { bold: true, color: RED, size: 34 }, { spacing: { before: 200, after: 0 } }),
  C("“Jnana Sangama”, Belagavi-560014", { bold: true, size: 26 }, { spacing: { after: 160 } }),
  new Paragraph({ alignment: CEN, spacing: { after: 200 }, children: [new ImageRun({ type: "png",
    data: fs.readFileSync(path.join(FIG, "logos", "vtu.png")), transformation: { width: 92, height: 127 } })] }),
  C("Computer Graphics", { size: 26 }),
  C("BCS515A", { size: 26 }),
  C("MINI PROJECT REPORT", { size: 26 }, { spacing: { after: 60 } }),
  C("GPU-Accelerated Real-Time Cloth Simulation", { bold: true, color: RED, size: 26 }),
  C("with Wind and Collision Detection", { bold: true, color: RED, size: 26 }, { spacing: { after: 200 } }),
  C("Submitted by", { bold: true, italics: true, size: 32 }, { spacing: { after: 60 } }),
  new Table({
    width: { size: 7200, type: WidthType.DXA }, columnWidths: [4300, 2900], alignment: CEN,
    borders: { top: { style: BorderStyle.NONE }, bottom: { style: BorderStyle.NONE }, left: { style: BorderStyle.NONE },
      right: { style: BorderStyle.NONE }, insideHorizontal: { style: BorderStyle.NONE }, insideVertical: { style: BorderStyle.NONE } },
    rows: [["NAME", "USN", true], ["Mikul Swamy", "1RF24CS103"], ["Mohamed Ali", "1RF24CS106"]].map(([a, b, h]) =>
      new TableRow({ children: [
        new TableCell({ width: { size: 4300, type: WidthType.DXA }, borders: { top: { style: BorderStyle.NONE }, bottom: { style: BorderStyle.NONE }, left: { style: BorderStyle.NONE }, right: { style: BorderStyle.NONE } },
          children: [new Paragraph({ spacing: { after: 40 }, children: [new TextRun({ text: a, bold: !!h, size: 26 })] })] }),
        new TableCell({ width: { size: 2900, type: WidthType.DXA }, borders: { top: { style: BorderStyle.NONE }, bottom: { style: BorderStyle.NONE }, left: { style: BorderStyle.NONE }, right: { style: BorderStyle.NONE } },
          children: [new Paragraph({ alignment: CEN, spacing: { after: 40 }, children: [new TextRun({ text: b, bold: !!h, size: 26 })] })] }),
      ] })),
  }),
  C("Under the Guidance of", { bold: true, size: 26 }, { spacing: { before: 200, after: 0 } }),
  C("Dr. Deepak N A", { size: 26 }),
  C("Professor", { size: 26 }),
  C("Dept. of Computer Science and Engineering,", { size: 26 }),
  C("RV Institute of Technology and Management.", { size: 26 }, { spacing: { after: 160 } }),
  C("Submitted in partial fulfillment for the award of degree of", { bold: true, italics: true, color: RED, size: 26 }, { spacing: { after: 100 } }),
  C("Bachelor of Engineering", { size: 26 }),
  C("In", { size: 26 }),
  C("Computer Science and Engineering", { size: 26 }, { spacing: { after: 140 } }),
  new Paragraph({ alignment: CEN, spacing: { after: 160 }, children: [new ImageRun({ type: "png",
    data: fs.readFileSync(path.join(FIG, "logos", "rv.png")), transformation: { width: 100, height: 100 } })] }),
  C("RV INSTITUTE OF TECHNOLOGY AND MANAGEMENT", { bold: true, size: 26 }),
  C("Chaitanya Layout, JP Nagar 8th Phase, Kothanur, Bangalore – 560076", { bold: true, size: 20 }),
  C("2026 – 27", { bold: true, size: 20 }),
];

// ------------------------------------------------------------------ contents
const pg = k => String(pages[k] || "");
const contents = [
  new Paragraph({ heading: HeadingLevel.TITLE, pageBreakBefore: true, children: [new TextRun("TABLE OF CONTENTS")] }),
  table(["Chapter No.", "Title", "Page No."], [
    ["", "**ABSTRACT**", pg("abstract")],
    ["", "**TABLE OF CONTENTS**", "2"],
    ["1", "**INTRODUCTION**", pg("ch1")],
    ["2", "**IMPLEMENTATION**", pg("ch2")],
    ["3", "**SNAPSHOTS AND RESULTS**", pg("ch3")],
    ["4", "**CONCLUSION AND FUTURE ENHANCEMENT**", pg("ch4")],
    ["5", "**REFERENCES**", pg("ch5")],
  ], [2600, 4600, 2400], [CEN, CEN, CEN]),
];

// ------------------------------------------------------------------ abstract
const abstract = [
  new Paragraph({ heading: HeadingLevel.TITLE, pageBreakBefore: true, children: [new TextRun("ABSTRACT")] }),
  P("Cloth is one of the most common deformable objects in computer graphics. Flags, curtains, clothing and tablecloths appear in nearly every game and animated film, yet simulating them in real time is expensive: the cloth must be represented by thousands of connected particles, and every one of them must be updated many times per frame. A 256 × 256 cloth already requires more than thirty million constraint evaluations per frame, far more than a single CPU core can deliver at sixty frames per second."),
  P("This mini project implements an interactive three-dimensional cloth simulator in C++17 and OpenGL in which the complete physics pipeline runs on the graphics processor through OpenGL 4.3 *compute shaders*. The cloth is modelled as a grid of particles connected by structural, shear and bend constraints, moved by gravity and a gusty aerodynamic wind force, and integrated with the Verlet method. It collides with an animated sphere and the ground, with friction. Constraints are solved by a race-free Jacobi scheme over ping-pong shader storage buffers, so every particle can be processed by its own GPU thread without atomic operations, and the resulting buffers are drawn directly as vertex buffers, so the cloth never leaves GPU memory. The scene is rendered with two-sided Blinn–Phong lighting, procedural fabric textures and stencil-based planar shadows."),
  P(`To evaluate the design, the identical algorithm was also implemented on the CPU, single- and multi-threaded. The GPU solver reproduces the CPU result to within ${B.diff1} m after one frame, which is single-precision rounding error, and was ${B.speedup} times faster than the single-threaded CPU solver on a cloth of ${B.maxParticles} particles in our measurements. Three interactive scenes demonstrate the system: a flag in gusty wind, a curtain struck by a swinging ball and a sheet dropped onto a sphere.`),
  P("Keywords: Cloth simulation, GPU computing, compute shaders, Verlet integration, position based dynamics, Jacobi solver, collision detection, planar shadows, OpenGL, real-time rendering."),
];

// ------------------------------------------------------------------ chapter 1
const ch1 = [
  ...chapter(1, "Introduction"),
  H2("1.1  Overview"),
  P("Interactive 3-D applications must produce a new image many times per second. Most objects in a scene are rigid: they move and rotate but never change shape. Cloth is different. It bends, folds and wrinkles, and how it moves depends both on its internal structure and on external forces such as gravity, wind and contact with other objects. A convincing simulation therefore models the cloth as many small connected pieces, typically a grid of particles linked by springs or distance constraints, and updates each of them several times per frame."),
  P("The cost grows with the number of particles. A small 32 × 32 cloth is cheap, but it looks coarse: folds are blocky and silhouettes are polygonal. A 256 × 256 cloth looks smooth but has 65,536 particles, each connected to twelve neighbours; with ten sub-steps and four constraint iterations per sub-step a single frame needs over 30 million constraint evaluations. The work is, however, highly parallel: in each pass every particle can be updated independently. This is exactly the kind of workload a GPU, with thousands of simple cores, is designed for."),
  P("OpenGL 4.3 introduced *compute shaders*, general-purpose GPU programs that run outside the drawing pipeline and read and write large *shader storage buffer objects* (SSBOs). This project uses them to run the entire cloth simulation on the GPU with the same portable API used for rendering, without CUDA or any vendor-specific tool, and measures how much faster this is than the same algorithm on the CPU."),
  H2("1.2  Problem Statement"),
  P("To design and implement an interactive real-time cloth simulation in OpenGL that models a cloth as a particle system with structural, shear and bend constraints, responds to gravity and wind, detects and resolves collisions with a moving sphere and the ground, and runs its physics entirely on the GPU using compute shaders; and to demonstrate, against an identical CPU implementation, that the GPU version produces the same result at a measurably lower cost."),
  H2("1.3  Objectives"),
  bullet("To model a cloth as a particle grid in which every particle is linked to twelve neighbours by structural, shear and bend constraints."),
  bullet("To integrate the motion with the Verlet method, including gravity, damping and a gusty wind force that depends on the orientation of the cloth surface."),
  bullet("To detect collisions with an animated sphere and the ground plane and respond with friction, so that the cloth drapes and clings instead of sliding through or off."),
  bullet("To implement the complete simulation in OpenGL 4.3 compute shaders with a race-free Jacobi constraint solver, and to render the cloth directly from GPU memory."),
  bullet("To implement the same algorithm on the CPU, single- and multi-threaded, and to compare speed and accuracy objectively with an automated benchmark."),
  bullet("To render the scene with lighting, procedural textures and shadows, and to provide interactive control of the camera, wind, resolution, sphere and solver."),
  H2("1.4  Scope of the Project"),
  P("The project covers cloth represented as a regular particle grid, colliding with analytic shapes (a sphere and a plane), in three demonstration scenes. Self-collision of the cloth, collision with arbitrary triangle meshes, cloth tearing and mouse-based grabbing of the cloth are outside the present scope and are discussed in Chapter 4 as future enhancements."),
  H2("1.5  Tools and Technologies"),
  table(["Component", "Technology used"], [
    ["Programming language", "C++17"],
    ["Graphics API", "OpenGL 4.3 Core Profile (3.3 fallback)"],
    ["Shading language", "GLSL 4.30 (compute), GLSL 3.30 (drawing)"],
    ["Window and input", "GLFW 3.3 / 3.4"],
    ["Function loader", "GLAD 2 (generated for OpenGL 4.3 core, vendored)"],
    ["Mathematics", "OpenGL Mathematics (GLM)"],
    ["Screenshots", "stb_image_write"],
    ["Build system", "CMake 3.14 or later (downloads GLFW/GLM if missing)"],
    ["Compiler", "MSVC (Visual Studio 2019+), GCC 9+ or Clang 10+"],
    ["Result graphs", "Python 3 with matplotlib"],
    ["Lines of code", "Approximately 1,750 across 30 source and shader files"],
  ], [3400, 5800], [LEFT, CEN]),
  caption("Table", 1, "Tools and technologies used."),
];

// ------------------------------------------------------------------ chapter 2
const ch2 = [
  ...chapter(2, "Implementation"),
  H2("2.1  System Architecture"),
  P("The application separates into three parts. The first sets up a scene: it builds the particle grid, pins the particles that are attached to a pole or rail and chooses the parameters. The second runs every frame: the active solver advances the simulation and the renderer draws the result. The third measures and verifies: an automated benchmark compares the solvers and checks that they agree."),
  ...figure(path.join(DIA, "arch.png"), 6.3, 2, "System architecture. Scene set-up on the left, the per-frame pipeline in the middle, measurement and verification on the right."),
  P("Each module has a single responsibility. `Scene.cpp` builds the initial particle layout; `ClothGPU` owns the GPU buffers and dispatches the compute shaders; `ClothCPU` implements the same algorithm on the CPU with an optional `ThreadPool`; both implement the common `ClothSolver` interface so that the application can switch between them at run time with the **G** key. `Renderer` draws the scene, `Shader` compiles GLSL programs, `Camera` is an orbit camera, and `Benchmark` measures and checks."),
  H2("2.2  Cloth Model"),
  P("The cloth is a regular grid of nx × ny particles. Each particle stores three values: its position x, its position at the previous sub-step x*, and its inverse mass w. A particle with w = 0 cannot move; this is how the flag is attached to its pole (left column) and the curtain to its rail (top row). Each particle is linked to up to twelve neighbours (Fig. 2.2), and the rest length L of each link is its length in the undeformed grid."),
  ...figure(path.join(DIA, "springs.png"), 4.6, 2, "The twelve constraints of one particle (red)."),
  P("The links are not stored anywhere. Because the grid is regular, the neighbours of particle (i, j) are found by index arithmetic, (i ± 1, j), (i ± 1, j ± 1), (i ± 2, j) and so on, and the rest length of each is computed from the grid spacing. This saves memory and, on the GPU, memory bandwidth, which is the real bottleneck of this kind of simulation."),
  H2("2.3  Verlet Integration"),
  P("A rendered frame of ΔT = 1/60 s is divided into S = 10 sub-steps of length Δt = ΔT / S. Velocities are not stored; they are implied by the last two positions, v = (x − x*) / Δt. Each sub-step moves every particle by"),
  EQ("x  ←  x + (1 − k_d) (x − x*) + a Δt²,        x*  ←  x_old"),
  P("where k_d = 0.01 is a small damping factor and a is the acceleration from gravity and wind. Verlet integration is second-order accurate and, combined with position constraints, very stable: a particle that is moved by a constraint or a collision automatically acquires the matching velocity, because its velocity is defined by where it is."),
  H2("2.4  Wind Model"),
  P("Wind acts on the surface of the cloth, so the force it produces depends on how the surface is oriented. With the unit vertex normal n and wind velocity u,"),
  EQ("a_wind  =  k_w ((u − v) · n) n"),
  P("Only the component of the relative wind that strikes the surface head-on produces a force: a sheet held edge-on to the wind feels nothing, a sheet facing it is pushed hard, and a sheet already moving with the wind is pushed less. A constant wind makes a flag stand out stiffly, so the speed is modulated by a smooth function of position and time,"),
  EQ("u  =  s d̂ (0.65 + 0.35 sin(2.1t + 1.7x + 1.1y) cos(1.3t + 2z))"),
  P("which produces gusts that travel across the flag and make it ripple. The default wind speed is s = 12 m/s and can be changed with the **+** and **–** keys."),
  H2("2.5  Constraint Solving using the Jacobi Method"),
  P("After integration the links are stretched or compressed. For a link from particle i to particle j with d = x_j − x_i, the correction that restores the rest length, shared between the two particles according to their inverse masses, is"),
  EQ("Δx_ij  =  k · w_i / (w_i + w_j) · (|d| − L) · d / |d|"),
  P("The stiffness k is 1.0 for structural, 0.8 for shear and 0.25 for bend links, so the cloth resists stretching strongly but folds easily, as real fabric does. If the neighbour is pinned (w_j = 0) the free particle takes the whole correction."),
  P("The classical approach, Gauss–Seidel, applies this correction one link at a time and updates the positions immediately. The result depends on the order of the links, and running it in parallel would let two GPU threads write the same particle at the same moment. This project instead uses a *Jacobi* iteration. Every particle reads only the positions from the previous iteration, adds up the corrections of all its links, and writes its own new position into a second buffer:"),
  EQ("x_i(new)  =  x_i + ω Σ_j Δx_ij"),
  P("Because each thread writes exactly one particle, no locks or atomic operations are needed. The two buffers are then swapped (“ping-pong”) for the next iteration. Jacobi iteration can overshoot when many corrections point the same way, so the sum is scaled by an under-relaxation factor ω = 0.25; in testing, values above about 0.4 made the solver diverge. Four iterations are run per sub-step."),
  H2("2.6  Collision Detection and Response"),
  P("Each scene contains a sphere with centre c and radius r, animated in the curtain scene and movable with the arrow keys, and a ground plane y = y₀. After every constraint iteration each particle is tested against both and, if it is inside, projected back to the surface with a small thickness h that prevents the cloth from flickering into the surface it rests on:"),
  EQ("if |x − c| < r + h :   x  ←  c + (r + h) (x − c) / |x − c|,        y  ←  max(y, y₀ + h)"),
  P("Friction is modelled by raising the damping factor from 0.01 to 0.3 for particles touching either surface, which removes most of their sliding velocity. Without it the dropped sheet slides off the sphere; with it the sheet clings and drapes. Because both obstacles are analytic shapes the test costs a few arithmetic operations per particle and fits the one-thread-per-particle model."),
  H2("2.7  GPU Implementation with Compute Shaders"),
  H3("2.7.1  Data Layout"),
  P("All particle data lives in four SSBOs of `vec4` elements: two position buffers for ping-pong (xyz is the position and w the inverse mass), the previous positions, and the vertex normals. Storing `vec4` rather than `vec3` matches the std430 alignment rules and lets the GPU read each particle in a single aligned 16-byte load."),
  H3("2.7.2  Per-Frame Pipeline"),
  P("Each frame performs S(1 + I) + 1 = 51 compute dispatches, each covering the whole grid with work groups of 16 × 16 threads, one thread per particle (Fig. 2.3). A `glMemoryBarrier` between dispatches guarantees that the writes of one pass are visible to the next."),
  ...figure(path.join(DIA, "pipeline.png"), 4.4, 2, "Per-frame GPU pipeline: S sub-steps of integration followed by I Jacobi iterations each, then normals and rendering."),
  new Paragraph({ alignment: CEN, spacing: { before: 120, after: 60 }, keepNext: true,
    children: [new TextRun({ text: "Listing 2.1  Core of the constraint compute shader (shaders/cloth_constraints.comp)", italics: true, size: 21 })] }),
  ...code([
    "layout(local_size_x = 16, local_size_y = 16) in;",
    "layout(std430, binding = 0) readonly  buffer PosIn  { vec4 posIn[];  };",
    "layout(std430, binding = 1) writeonly buffer PosOut { vec4 posOut[]; };",
    "...",
    "vec3 delta = vec3(0.0);",
    "for (int n = 0; n < 12; ++n) {                       // 4 structural, 4 shear, 4 bend",
    "    ivec2 q = id + NB[n].xy;",
    "    if (q.x < 0 || q.y < 0 || q.x >= uGrid.x || q.y >= uGrid.y) continue;",
    "    vec4  xj   = posIn[q.y * uGrid.x + q.x];",
    "    vec3  d    = xj.xyz - x.xyz;",
    "    float len  = length(d);",
    "    float rest = length(vec2(NB[n].xy) * uSpacing);",
    "    delta += uStiffness[NB[n].z] * (wi / (wi + xj.w)) * (len - rest) * (d / len);",
    "}",
    "vec3 next = x.xyz + uRelax * delta;",
    "// sphere and floor collision, then write this particle only",
    "posOut[k] = vec4(next, wi);",
  ]),
  H3("2.7.3  Zero-Copy Rendering"),
  P("An OpenGL buffer object can be bound both as an SSBO and as a vertex buffer. The renderer therefore draws the cloth directly from the simulation output: it binds the current position SSBO and the normal SSBO as vertex attributes and issues one `glDrawElements` call with a static index buffer containing two triangles per grid cell. No cloth data crosses between CPU and GPU memory during the simulation. The CPU solver, by contrast, must upload both buffers with `glBufferSubData` every frame."),
  H3("2.7.4  Timing"),
  P("GPU time is measured with GL_TIME_ELAPSED timer queries around the dispatches. In interactive use the query from three frames earlier is read, so that the CPU never waits for the GPU; in the benchmark the result is read immediately for exact figures."),
  H2("2.8  Rendering"),
  H3("2.8.1  Lighting and Texturing"),
  P("The cloth is lit with the Blinn–Phong model: ambient, diffuse and a soft specular term. Cloth has two sides, so the normal is flipped whenever the camera sees the back face, and face culling is disabled. The fabric patterns, a two-colour banner for the flag, red and white checks for the sheet and soft folds for the curtain, together with a fine woven texture, are all computed procedurally in the fragment shader from texture coordinates, so the project needs no image files."),
  H3("2.8.2  Planar Shadows"),
  P("Shadows on the floor are produced by planar projection. Every object is drawn a second time through the matrix"),
  EQ("M  =  (P · L) I − L Pᵀ"),
  P("which flattens it onto the floor plane P = (0, 1, 0, −y₀) along the light direction L, in a translucent black. Where the cloth folds over itself, two layers would project to the same pixel and darken it twice. The stencil buffer prevents this: each shadow pixel increments the stencil value and is only drawn while that value is still zero, so every floor pixel is darkened exactly once."),
  H2("2.9  OpenGL Pipeline and Functions Used"),
  P("Static geometry (sphere, cylinder, floor and the cloth’s index and texture-coordinate buffers) is uploaded once into vertex array objects. Cloth positions and normals are produced on the GPU and never uploaded."),
  table(["OpenGL function", "Purpose in this project"], [
    ["glCreateShader(GL_COMPUTE_SHADER), glCompileShader, glLinkProgram", "Build the three compute programs and the drawing programs"],
    ["glGenBuffers, glBufferData", "Allocate the particle SSBOs and static vertex data"],
    ["glBindBufferBase(GL_SHADER_STORAGE_BUFFER)", "Attach position, previous and normal buffers to shader binding points"],
    ["glDispatchCompute", "Launch one thread per particle for each simulation pass"],
    ["glMemoryBarrier", "Make one pass’s writes visible to the next pass and to vertex fetch"],
    ["glGenVertexArrays, glVertexAttribPointer", "Use the SSBOs directly as vertex attributes"],
    ["glDrawElements", "Draw the cloth grid, sphere, pole and floor"],
    ["glEnable(GL_DEPTH_TEST)", "Hidden-surface removal by depth buffering"],
    ["glStencilFunc, glStencilOp", "Darken each shadow pixel exactly once"],
    ["glBlendFunc, glPolygonOffset", "Translucent shadows without z-fighting on the floor"],
    ["glPolygonMode(GL_LINE)", "Wireframe display of the particle grid"],
    ["glBeginQuery(GL_TIME_ELAPSED)", "Measure GPU simulation time"],
    ["glMapBufferRange, glGetBufferSubData", "Unpin particles, read positions back for checks"],
    ["glReadPixels", "Framebuffer read-back for screenshots"],
    ["glUniform*, glUniformMatrix4fv", "Supply simulation parameters, matrices and lighting"],
  ], [4300, 4900], [LEFT, CEN]),
  caption("Table", 2, "Principal OpenGL functions used and their role."),
  P("Seven GLSL programs are used: three compute shaders (integration, constraints, normals), a cloth shader with two-sided lighting and procedural fabric, a shader for solid objects, a floor shader, and the shadow pass, which reuses the cloth and object shaders with the projection matrix applied."),
  H2("2.10  User Interaction"),
  table(["Input", "Action"], [
    ["Left mouse drag / scroll", "Rotate / zoom the camera"],
    ["1, 2, 3", "Flag, curtain or drape scene"],
    ["G", "Switch between GPU and CPU solver (cloth shape is kept)"],
    ["T", "CPU solver: one thread or all threads"],
    ["[  and  ]", "Halve / double the cloth resolution (16 to 1024 per side)"],
    ["W, +, –", "Wind on/off, wind speed"],
    ["Arrow keys, PgUp, PgDn", "Move the sphere"],
    ["P", "Release the pinned particles so the cloth falls"],
    ["R, Space", "Reset the scene, pause"],
    ["F, C", "Wireframe, save a screenshot"],
    ["H, Esc", "Print help, quit"],
  ], [3200, 6000], [CEN, LEFT]),
  caption("Table", 2, "Keyboard and mouse controls."),
  P("The window title shows the scene, the active solver, the number of particles, the simulation time per frame and the frame rate, so the effect of every change can be observed live."),
  H2("2.11  Verification"),
  P("The CPU solver (`ClothCPU.cpp`) was written to mirror the compute shaders line by line: the same equations, constants, neighbour order and ping-pong scheme. This makes it a reference against which the GPU code can be checked. The benchmark runs both on the same 64 × 64 flag and compares every particle position."),
  P(`After one frame the largest difference is ${B.diff1} m, which is single-precision rounding. The two implementations therefore compute the same thing. Over longer runs the differences grow, because a flag flapping in gusty wind is a chaotic system in which any floating-point difference is amplified, but the quality of the result is the same: after two seconds the mean stretch of the structural links is ${B.strainCpu} % on the CPU and ${B.strainGpu} % on the GPU.`),
  P("Development also uncovered a crash on exit caused by deleting OpenGL objects after the context had been destroyed; the application now releases all GPU resources before closing the window."),
  H2("2.12  Performance Benchmarking"),
  P("Running `clothsim --benchmark results.csv` simulates the flag scene, which exercises wind, pins and collisions, with each of the three solvers (one CPU thread, all CPU threads, GPU) at five sizes from 32 × 32 to 512 × 512 particles. Three warm-up frames are discarded and the mean simulation time of the following frames is written to a CSV file, together with the accuracy figures. Rendering is excluded so that only the simulation is compared. The script `tools/make_results.py` turns the CSV into the graphs and tables of Chapter 3."),
];

// ------------------------------------------------------------------ chapter 3
const perfRows = sizes.map(n => [
  `${n} × ${n}`, fmtInt(n * n), ...solvers.map(s => ms(s, n).toFixed(2)), `${(ms(base, n) / ms(gpu, n)).toFixed(1)} ×`,
]);
const perfWidths = [1300, 1300, ...solvers.map(() => Math.floor(5000 / solvers.length)), 1600];
const ch3 = [
  ...chapter(3, "Snapshots and Results"),
  H2("3.1  Measured Performance"),
  P(`Flag scene, S = 10 sub-steps and I = 4 iterations per frame. Measured on **${B.renderer}** with ${B.threads} CPU threads.` +
    (B.soft ? " This renderer is a software implementation of OpenGL that executes the compute shaders on the same CPU, so the GPU figures below are a lower bound; on a dedicated graphics card the compute-shader solver is considerably faster. Running the benchmark on the target laptop and then this script updates every figure in this chapter." : "")),
  table(["Grid", "Particles", ...solvers.map(s => `${s} (ms)`), "GPU speed-up"], perfRows,
    perfWidths, perfWidths.map(() => CEN)),
  caption("Table", 3, "Simulation time per frame of the three solvers."),
  P(`For the smallest cloth the GPU is not faster: 51 dispatches per frame carry a fixed cost that a thousand particles cannot hide, and the multi-threaded CPU solver is slower than the single-threaded one because waking the worker threads costs more than the work. From 64 × 64 upwards the order reverses. All three solvers scale linearly with the number of particles, but the GPU solver has the smallest slope; at ${B.maxParticles} particles it needs ${B.gpuMs} ms per frame against ${B.cpuMs} ms for one CPU thread, a speed-up of ${B.speedup} × (${B.speedupMT} × over all CPU threads). The largest cloth that fitted in the 16.7 ms of a 60 FPS frame was ${B.realtime}.`),
  ...figure(path.join(FIG, "benchmark_time.png"), 5.6, 3, "Simulation time per frame against cloth size (log–log). Below the dashed line the simulation fits in a 60 FPS frame."),
  ...figure(path.join(FIG, "benchmark_speedup.png"), 5.6, 3, "Speed-up of the multi-threaded CPU and GPU solvers over one CPU thread."),
  H2("3.2  Cloth Quality"),
  table(["Scene", "32 × 32", "64 × 64", "128 × 128", "256 × 256"], [
    ["Flag", "0.79 %", "1.44 %", "4.11 %", "14.99 %"],
    ["Curtain", "0.34 %", "1.40 %", "5.52 %", "20.09 %"],
    ["Drape", "0.72 %", "1.19 %", "2.92 %", "7.67 %"],
  ], [1800, 1800, 1800, 1800, 1800], [LEFT, CEN, CEN, CEN, CEN]),
  caption("Table", 3, "Mean stretch of the structural links after 120 frames (S = 10, I = 4, ω = 0.25)."),
  P("Real cloth hardly stretches, so the mean stretch of the structural links is a direct measure of solver quality. It stays below 1.5 % up to 64 × 64 and rises with resolution, because a Jacobi iteration moves a correction only one neighbour further and a fixed budget of iterations therefore reaches less of a larger grid. The cost of stiffness is predictable: at 256 × 256, doubling the iterations from 4 to 8 halves the stretch of the curtain from 20.1 % to 10.8 %. The number of iterations is a command-line option (`--iterations`), so speed can be traded for stiffness."),
  H2("3.3  Snapshots"),
  ...figure(path.join(FIG, "flag.png"), 6.0, 3, "Scene 1: a flag in gusty wind (128 × 128 particles). Travelling gusts make it ripple while the left edge stays pinned to the pole."),
  ...figure(path.join(FIG, "curtain.png"), 6.0, 3, "Scene 2: a curtain hanging from a rail, pushed aside by a swinging ball. The curtain wraps around the ball and swings back after it passes."),
  ...figure(path.join(FIG, "drape.png"), 6.0, 3, "Scene 3: a sheet dropped onto a sphere drapes over it and folds on the floor. The planar shadow is darkened once per pixel by the stencil test."),
  ...imageRow(["drop_20", "drop_45", "drop_90"].map(f => path.join(FIG, f + ".png")), ["(a) frame 20", "(b) frame 45", "(c) frame 90"], 6.3),
  caption("Fig.", 3, "The sheet falling onto the sphere: free fall, first contact, and draping with friction."),
  ...figure(path.join(FIG, "drape_wire.png"), 5.2, 3, "Wireframe mode (F key) showing the underlying 32 × 32 particle grid."),
  ...imageRow(["res_16", "res_32", "res_128"].map(f => path.join(FIG, f + ".png")), ["(a) 16 × 16", "(b) 32 × 32", "(c) 128 × 128"], 6.3),
  caption("Fig.", 3, "The same drape at three resolutions. More particles give finer folds and a smoother silhouette, which is why a faster solver matters."),
];

// ------------------------------------------------------------------ chapter 4
const ch4 = [
  ...chapter(4, "Conclusion and Future Enhancement"),
  H2("4.1  Conclusion"),
  P(`A real-time cloth simulator has been designed, implemented and measured. Integration, wind, constraint solving, collision handling and normal calculation all run on the GPU in OpenGL compute shaders, and the cloth is drawn directly from the simulation buffers without ever being copied to the CPU. A Jacobi constraint solver over ping-pong buffers makes the algorithm free of write conflicts, so every particle can be processed by its own thread. Against an identical CPU implementation the GPU solver produces the same result and was ${B.speedup} times faster on the largest cloth in our measurements.`),
  P("Several findings are worth recording."),
  bullet("A GPU is not automatically faster. For a cloth of a thousand particles the fixed cost of 51 dispatches per frame makes the GPU solver the slowest of the three; it wins from a few thousand particles upwards, and its lead grows with the size of the cloth."),
  bullet("Writing the CPU and GPU versions to mirror each other turned the CPU version into a test: agreement to 10⁻⁷ m after one frame proves the shaders correct in a way that watching the animation cannot."),
  bullet("The Jacobi solver trades stiffness for parallelism. Its stretch grows with resolution for a fixed number of iterations, and its relaxation factor must stay below about 0.4 to remain stable. Both effects were measured rather than assumed."),
  H2("4.2  Future Enhancement"),
  bullet("**Self-collision.** Folds can currently pass through each other. A uniform spatial hash grid built on the GPU each frame would let every particle find nearby particles from other parts of the cloth and push them apart."),
  bullet("**Collision with arbitrary meshes.** Replacing the analytic sphere with a signed distance field of a character or furniture model would allow clothing and tablecloths on real objects."),
  bullet("**Tearing.** Links stretched beyond a threshold could be removed, letting the cloth rip under strong wind or a fast-moving ball."),
  bullet("**XPBD and faster convergence.** Extended Position Based Dynamics would make stiffness independent of the iteration count, and Chebyshev or multigrid acceleration would let large cloths converge in fewer iterations."),
  bullet("**Shared-memory tiling.** Loading a tile of particles into work-group shared memory would let the twelve neighbour reads come from on-chip memory instead of global memory."),
  bullet("**Interaction and shadows.** Grabbing and dragging the cloth with the mouse, and shadow mapping so that the cloth shadows itself and the sphere."),
];

// ------------------------------------------------------------------ chapter 5
const refs = [
  "X. Provot, “Deformation Constraints in a Mass-Spring Model to Describe Rigid Cloth Behavior,” in *Proceedings of Graphics Interface ’95*, 1995, pp. 147–154.",
  "D. Baraff and A. Witkin, “Large Steps in Cloth Simulation,” in *Proceedings of SIGGRAPH ’98*, ACM, 1998, pp. 43–54.",
  "T. Jakobsen, “Advanced Character Physics,” in *Proceedings of the Game Developers Conference*, 2001.",
  "M. Müller, B. Heidelberger, M. Hennix and J. Ratcliff, “Position Based Dynamics,” *Journal of Visual Communication and Image Representation*, vol. 18, no. 2, pp. 109–118, 2007.",
  "M. Macklin, M. Müller, N. Chentanez and T.-Y. Kim, “Unified Particle Physics for Real-Time Applications,” *ACM Transactions on Graphics*, vol. 33, no. 4, article 153, 2014.",
  "M. Macklin, M. Müller and N. Chentanez, “XPBD: Position-Based Simulation of Compliant Constrained Dynamics,” in *Proceedings of Motion in Games (MIG ’16)*, ACM, 2016, pp. 49–54.",
  "L. Verlet, “Computer ‘Experiments’ on Classical Fluids. I. Thermodynamical Properties of Lennard-Jones Molecules,” *Physical Review*, vol. 159, no. 1, pp. 98–103, 1967.",
  "R. Bridson, R. Fedkiw and J. Anderson, “Robust Treatment of Collisions, Contact and Friction for Cloth Animation,” *ACM Transactions on Graphics*, vol. 21, no. 3, pp. 594–603, 2002.",
  "J. F. Blinn, “Models of Light Reflection for Computer Synthesized Pictures,” in *Proceedings of SIGGRAPH ’77*, ACM, 1977, pp. 192–198.",
  "J. F. Blinn, “Me and My (Fake) Shadow,” *IEEE Computer Graphics and Applications*, vol. 8, no. 1, pp. 82–86, 1988.",
  "M. Segal and K. Akeley, *The OpenGL Graphics System: A Specification (Version 4.3, Core Profile)*, The Khronos Group, 2012.",
];
const ch5 = [
  ...chapter(5, "References"),
  ...refs.map((r, i) => new Paragraph({
    alignment: AlignmentType.LEFT, spacing: { after: 160, line: 300 },
    indent: { left: 560, hanging: 560 },
    children: [new TextRun(`[${i + 1}]\t`), ...runs(r)],
  })),
];

// ------------------------------------------------------------------ document
const pageBorder = { style: BorderStyle.SINGLE, size: 8, color: "000000", space: 24 };
const doc = new Document({
  creator: "Mikul Swamy, Mohamed Ali",
  title: "GPU-Accelerated Real-Time Cloth Simulation - Mini Project Report",
  styles: {
    default: { document: { run: { font: FONT, size: 24 } } },
    paragraphStyles: [
      { id: "Title", name: "Title", basedOn: "Normal", run: { font: FONT, size: 32, bold: true },
        paragraph: { alignment: AlignmentType.CENTER, spacing: { before: 0, after: 240 }, keepNext: true } },
      { id: "Heading1", name: "Heading 1", basedOn: "Normal", next: "Normal", quickFormat: true,
        run: { font: FONT, size: 32, bold: true, color: "000000" },
        paragraph: { alignment: AlignmentType.CENTER, spacing: { before: 0, after: 0 }, keepNext: true, outlineLevel: 0 } },
      { id: "Heading2", name: "Heading 2", basedOn: "Normal", next: "Normal", quickFormat: true,
        run: { font: FONT, size: 26, bold: true, color: "000000" },
        paragraph: { spacing: { before: 200, after: 80 }, keepNext: true, outlineLevel: 1 } },
      { id: "Heading3", name: "Heading 3", basedOn: "Normal", next: "Normal", quickFormat: true,
        run: { font: FONT, size: 24, bold: true, color: "000000" },
        paragraph: { spacing: { before: 160, after: 60 }, keepNext: true, outlineLevel: 2 } },
    ],
  },
  numbering: { config: [{ reference: "bullets", levels: [{ level: 0, format: LevelFormat.BULLET, text: "•",
    alignment: AlignmentType.LEFT, style: { paragraph: { indent: { left: 540, hanging: 270 } } } }] }] },
  sections: [{
    properties: {
      titlePage: true,
      page: {
        size: { width: 11906, height: 16838 },                       // A4
        margin: { top: 1300, bottom: 1300, left: 1300, right: 1300 },
        borders: { pageBorderTop: pageBorder, pageBorderBottom: pageBorder, pageBorderLeft: pageBorder,
          pageBorderRight: pageBorder, pageBorders: { display: PageBorderDisplay.ALL_PAGES, offsetFrom: PageBorderOffsetFrom.TEXT } },
      },
    },
    footers: {
      first: new Footer({ children: [new Paragraph("")] }),
      default: new Footer({ children: [new Paragraph({ alignment: AlignmentType.CENTER,
        children: [new TextRun({ children: [PageNumber.CURRENT], size: 20 })] })] }),
    },
    children: [...cover, ...contents, ...abstract, ...ch1, ...ch2, ...ch3, ...ch4, ...ch5],
  }],
});

const out = path.join(__dirname, "report.docx");
Packer.toBuffer(doc).then(buf => { fs.writeFileSync(out, buf); console.log("wrote", out); });
