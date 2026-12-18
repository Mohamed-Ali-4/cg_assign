// main.cpp - GPU-Accelerated Cloth Simulation using OpenGL Compute Shaders
//
// Window, input handling, main loop and command-line options.
// Run with --help for the list of options, press H in the window for the controls.
#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include "Benchmark.h"
#include "Camera.h"
#include "ClothCPU.h"
#include "ClothGPU.h"
#include "Renderer.h"
#include "Screenshot.h"
#include "Shader.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

namespace {

struct App {
    SimParams params;
    ClothState initState;
    Scene scene = Scene::Flag;
    std::unique_ptr<ClothSolver> solver;
    Renderer renderer;
    Camera camera;
    bool gpuAvailable = false;
    bool useGpu = true;
    int cpuThreads = 1;
    bool paused = false;
    bool wireframe = false;
    bool resetRequested = false;
    bool releaseRequested = false;
    bool screenshotRequested = false;
    glm::vec3 sphereOffset{0.0f};
    float simTime = 0.0f;
    double lastX = 0, lastY = 0;
    bool dragging = false;
    int width = 1280, height = 720;
};

App* g_app = nullptr;

void printControls() {
    std::printf(
        "\nControls\n"
        "  Mouse drag / scroll : rotate / zoom camera\n"
        "  1 2 3               : scene (flag, curtain, drop on sphere)\n"
        "  G                   : switch GPU compute <-> CPU solver\n"
        "  T                   : CPU solver 1 thread <-> all threads\n"
        "  [ ]                 : halve / double cloth resolution\n"
        "  W                   : wind on/off      + - : wind speed\n"
        "  Arrows, PgUp/PgDn   : move the sphere\n"
        "  P                   : release pinned corners (cloth falls)\n"
        "  R                   : reset scene      Space : pause\n"
        "  F                   : wireframe        C     : save screenshot\n"
        "  H                   : this help        Esc   : quit\n\n");
}

void createSolver(App& a) {
    if (a.useGpu && a.gpuAvailable) {
        auto gpu = std::make_unique<ClothGPU>();
        if (gpu->ok()) {
            a.solver = std::move(gpu);
            return;
        }
        std::fprintf(stderr, "Compute shaders failed to build - using the CPU solver\n");
        a.gpuAvailable = false;
    }
    a.useGpu = false;
    a.solver = std::make_unique<ClothCPU>(a.cpuThreads);
}

void resetScene(App& a) {
    a.params.windOn = true;
    initScene(a.scene, a.params, a.initState);
    a.simTime = 0.0f;
    a.params.sphere = sceneSphere(a.scene, a.params, 0.0f, a.sphereOffset);
    a.renderer.setGrid(a.params.nx, a.params.ny);
    a.solver->reset(a.params, a.initState);
}

// Swap solver but keep the current cloth shape
void switchSolver(App& a) {
    std::vector<glm::vec4> pos;
    a.solver->readPositions(pos);
    createSolver(a);
    ClothState s;
    s.pos = pos;
    s.prev = pos;   // restart with zero velocity
    a.solver->reset(a.params, s);
}

void keyCallback(GLFWwindow* w, int key, int, int action, int) {
    if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
    App& a = *g_app;
    SimParams& p = a.params;
    switch (key) {
        case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(w, 1); break;
        case GLFW_KEY_1: a.scene = Scene::Flag;    a.sphereOffset = {}; a.resetRequested = true; break;
        case GLFW_KEY_2: a.scene = Scene::Curtain; a.sphereOffset = {}; a.resetRequested = true; break;
        case GLFW_KEY_3: a.scene = Scene::Drape;   a.sphereOffset = {}; a.resetRequested = true; break;
        case GLFW_KEY_R: a.resetRequested = true; break;
        case GLFW_KEY_P: a.releaseRequested = true; break;
        case GLFW_KEY_SPACE: a.paused = !a.paused; break;
        case GLFW_KEY_F: a.wireframe = !a.wireframe; break;
        case GLFW_KEY_C: a.screenshotRequested = true; break;
        case GLFW_KEY_H: printControls(); break;
        case GLFW_KEY_W: p.windOn = !p.windOn; break;
        case GLFW_KEY_EQUAL: case GLFW_KEY_KP_ADD: p.windSpeed = std::min(p.windSpeed + 1.0f, 30.0f); break;
        case GLFW_KEY_MINUS: case GLFW_KEY_KP_SUBTRACT: p.windSpeed = std::max(p.windSpeed - 1.0f, 0.0f); break;
        case GLFW_KEY_G:
            if (!a.gpuAvailable) { std::printf("GPU solver needs OpenGL 4.3\n"); break; }
            a.useGpu = !a.useGpu;
            switchSolver(a);
            break;
        case GLFW_KEY_T:
            a.cpuThreads = a.cpuThreads == 1 ? int(std::max(2u, std::thread::hardware_concurrency())) : 1;
            if (!a.useGpu) switchSolver(a);
            break;
        case GLFW_KEY_LEFT_BRACKET:  if (p.nx > 16)   { p.nx /= 2; p.ny /= 2; a.resetRequested = true; } break;
        case GLFW_KEY_RIGHT_BRACKET: if (p.nx < 1024) { p.nx *= 2; p.ny *= 2; a.resetRequested = true; } break;
        case GLFW_KEY_LEFT:      a.sphereOffset.x -= 0.05f; break;
        case GLFW_KEY_RIGHT:     a.sphereOffset.x += 0.05f; break;
        case GLFW_KEY_UP:        a.sphereOffset.z -= 0.05f; break;
        case GLFW_KEY_DOWN:      a.sphereOffset.z += 0.05f; break;
        case GLFW_KEY_PAGE_UP:   a.sphereOffset.y += 0.05f; break;
        case GLFW_KEY_PAGE_DOWN: a.sphereOffset.y -= 0.05f; break;
        default: break;
    }
}

void mouseButtonCallback(GLFWwindow* w, int button, int action, int) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        g_app->dragging = action == GLFW_PRESS;
        glfwGetCursorPos(w, &g_app->lastX, &g_app->lastY);
    }
}

void cursorCallback(GLFWwindow*, double x, double y) {
    if (g_app->dragging) g_app->camera.rotate(float(x - g_app->lastX), float(y - g_app->lastY));
    g_app->lastX = x;
    g_app->lastY = y;
}

void scrollCallback(GLFWwindow*, double, double dy) { g_app->camera.zoom(float(dy)); }

void framebufferCallback(GLFWwindow*, int w, int h) {
    g_app->width = w;
    g_app->height = h;
    glViewport(0, 0, w, h);
}

std::string exeDir(const char* argv0) {
    std::string s(argv0);
    size_t k = s.find_last_of("/\\");
    return k == std::string::npos ? std::string(".") : s.substr(0, k);
}

void usage() {
    std::printf(
        "Usage: clothsim [options]\n"
        "  --scene 1|2|3        flag / curtain / drop onto sphere (default 1)\n"
        "  --n N                cloth resolution N x N particles (default 128)\n"
        "  --cpu                start with the CPU solver\n"
        "  --threads T          CPU solver threads (default 1)\n"
        "  --substeps S         physics sub-steps per frame (default 10)\n"
        "  --iterations I       constraint iterations per sub-step, even (default 4)\n"
        "  --relax W            Jacobi relaxation factor (default 0.25)\n"
        "  --size WxH           window size (default 1280x720)\n"
        "  --wire               start in wireframe\n"
        "  --frames F           quit after F frames (for scripted runs)\n"
        "  --release-at F       unpin the cloth at frame F\n"
        "  --camera Y,P,D       camera yaw, pitch (radians) and distance\n"
        "  --screenshot FILE    save a PNG of the last frame (use with --frames)\n"
        "  --benchmark FILE     run the CPU vs GPU benchmark, write CSV and quit\n"
        "  --maxn N             largest grid size in the benchmark (default 512)\n");
}

} // namespace

int main(int argc, char** argv) {
    auto appPtr = std::make_unique<App>();   // destroyed before the GL context goes away
    App& app = *appPtr;
    g_app = &app;
    int maxFrames = -1, releaseAt = -1, maxN = 512;
    std::string screenshotPath, benchmarkPath;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--help" || a == "-h") { usage(); return 0; }
        else if (a == "--scene") app.scene = Scene(std::clamp(std::atoi(next()), 1, 3));
        else if (a == "--n") app.params.nx = app.params.ny = std::max(4, std::atoi(next()));
        else if (a == "--cpu") app.useGpu = false;
        else if (a == "--threads") app.cpuThreads = std::max(1, std::atoi(next()));
        else if (a == "--substeps") app.params.substeps = std::max(1, std::atoi(next()));
        else if (a == "--iterations") app.params.iterations = std::max(2, std::atoi(next()) / 2 * 2);
        else if (a == "--relax") app.params.relax = float(std::atof(next()));
        else if (a == "--size") std::sscanf(next(), "%dx%d", &app.width, &app.height);
        else if (a == "--wire") app.wireframe = true;
        else if (a == "--frames") maxFrames = std::atoi(next());
        else if (a == "--release-at") releaseAt = std::atoi(next());
        else if (a == "--camera") std::sscanf(next(), "%f,%f,%f", &app.camera.yaw, &app.camera.pitch, &app.camera.distance);
        else if (a == "--screenshot") screenshotPath = next();
        else if (a == "--benchmark") benchmarkPath = next();
        else if (a == "--maxn") maxN = std::atoi(next());
        else { std::fprintf(stderr, "Unknown option %s\n", a.c_str()); usage(); return 1; }
    }

    if (!glfwInit()) { std::fprintf(stderr, "GLFW init failed\n"); return 1; }

    // Ask for OpenGL 4.3 (compute shaders). If that fails (e.g. macOS) fall back to 3.3 + CPU solver.
    GLFWwindow* win = nullptr;
    for (int minor : {3, -1}) {
        glfwDefaultWindowHints();
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, minor >= 0 ? 4 : 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, minor >= 0 ? minor : 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
        glfwWindowHint(GLFW_STENCIL_BITS, 8);
        glfwWindowHint(GLFW_SAMPLES, 4);
        if (!benchmarkPath.empty()) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        win = glfwCreateWindow(app.width, app.height, "GPU Cloth Simulation", nullptr, nullptr);
        if (win) { app.gpuAvailable = minor >= 0; break; }
    }
    if (!win) { std::fprintf(stderr, "Could not create an OpenGL 3.3+ window\n"); glfwTerminate(); return 1; }
    glfwMakeContextCurrent(win);
    glfwSwapInterval(benchmarkPath.empty() && maxFrames < 0 ? 1 : 0);
    if (!gladLoadGL(glfwGetProcAddress)) { std::fprintf(stderr, "Failed to load OpenGL\n"); return 1; }
    std::printf("OpenGL %s | %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
    if (!app.gpuAvailable) std::printf("OpenGL 4.3 not available: GPU solver disabled, using CPU\n");

    // find the shader folder: next to the exe, current directory, or the source folder
    std::string dir;
    for (std::string d : {exeDir(argv[0]) + "/shaders/", std::string("shaders/"),
#ifdef CLOTH_SHADER_DIR
                          std::string(CLOTH_SHADER_DIR),
#endif
                          std::string("../shaders/"), std::string("../../shaders/")}) {
        if (!Shader::readFile(d + "cloth.vert").empty()) { dir = d; break; }
    }
    if (dir.empty()) { std::fprintf(stderr, "Could not find the shaders folder\n"); return 1; }
    std::printf("Shaders: %s\n", dir.c_str());
    Shader::setShaderDir(dir);

    if (!benchmarkPath.empty()) {
        int rc = runBenchmark(benchmarkPath, app.gpuAvailable, maxN);
        appPtr.reset();
        glfwDestroyWindow(win);
        glfwTerminate();
        return rc;
    }

    glfwSetKeyCallback(win, keyCallback);
    glfwSetMouseButtonCallback(win, mouseButtonCallback);
    glfwSetCursorPosCallback(win, cursorCallback);
    glfwSetScrollCallback(win, scrollCallback);
    glfwSetFramebufferSizeCallback(win, framebufferCallback);
    glfwGetFramebufferSize(win, &app.width, &app.height);
    glViewport(0, 0, app.width, app.height);
    glEnable(GL_MULTISAMPLE);

    if (!app.renderer.init()) { std::fprintf(stderr, "Failed to load render shaders\n"); return 1; }
    createSolver(app);
    resetScene(app);
    printControls();

    int frame = 0;
    double titleTimer = glfwGetTime(), fpsFrames = 0, simAccum = 0;
    while (!glfwWindowShouldClose(win)) {
        glfwPollEvents();
        if (app.resetRequested) { app.resetRequested = false; resetScene(app); }
        if (app.releaseRequested || frame == releaseAt) { app.releaseRequested = false; app.solver->releasePins(); }

        if (!app.paused) {
            app.params.sphere = sceneSphere(app.scene, app.params, app.simTime, app.sphereOffset);
            app.solver->stepFrame(app.params, app.simTime);
            app.simTime += app.params.frameDt;
            simAccum += app.solver->lastSimMs();
        }
        app.renderer.draw(app.camera, float(app.width) / float(std::max(app.height, 1)), *app.solver,
                          app.params, app.scene, app.wireframe);

        ++frame;
        bool last = maxFrames > 0 && frame >= maxFrames;
        if (app.screenshotRequested || (last && !screenshotPath.empty())) {
            std::string path = !screenshotPath.empty() && last ? screenshotPath
                                                               : "screenshot_" + std::to_string(frame) + ".png";
            saveScreenshot(path, app.width, app.height);
            app.screenshotRequested = false;
        }
        glfwSwapBuffers(win);
        if (last) {
            std::vector<glm::vec4> pos;
            app.solver->readPositions(pos);
            std::printf("Mean stretch of structural links after %d frames: %.2f%%\n", frame,
                        measureStrain(pos, app.params));
            break;
        }

        ++fpsFrames;
        double now = glfwGetTime();
        if (now - titleTimer > 0.5) {
            char title[256];
            std::snprintf(title, sizeof title,
                          "GPU Cloth Sim | %s | %s | %dx%d = %d particles | sim %.2f ms | %.0f FPS | wind %s %.0f m/s%s",
                          sceneName(app.scene), app.solver->name(), app.params.nx, app.params.ny,
                          app.params.nx * app.params.ny, simAccum / fpsFrames, fpsFrames / (now - titleTimer),
                          app.params.windOn ? "on" : "off", app.params.windSpeed, app.paused ? " | PAUSED" : "");
            glfwSetWindowTitle(win, title);
            titleTimer = now;
            fpsFrames = 0;
            simAccum = 0;
        }
    }

    app.solver.reset();
    app.renderer.shutdown();
    appPtr.reset();
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}
