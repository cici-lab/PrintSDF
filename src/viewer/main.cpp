// Interactive viewer: Win32 window + threaded software sphere tracer.
// No external dependencies -- GLFW/ImGui arrive in W2 once the GPU backend exists.
//
// Controls
//   drag left mouse : orbit        wheel : zoom
//   M : cycle mode (union / smooth / subtract / sphere only)
//   A / a : sphere radius -/+      B / b : box size -/+      K / k : blend width -/+
//   E : export mesh (out.obj + out.stl)      S : save scene.json      O : reload scene.json
//   H : toggle help overlay                   Esc : quit
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <windows.h>
#include <windowsx.h>

#include "printsdf/json.h"
#include "printsdf/mesh.h"
#include "printsdf/scene.h"
#include "render/cpu_renderer.h"

using namespace printsdf;

namespace {

constexpr int kRenderWidth = 512;
constexpr int kRenderHeight = 384;

struct AppState {
  SceneParams params;
  float yaw = 0.9f;
  float pitch = 0.45f;
  float distance = 3.1f;
  int mode_cycle = 1;
  bool show_help = true;
  bool dirty = true;
  double last_frame_ms = 0.0;

  std::vector<unsigned char> rgb;
  RenderStats stats;
  std::string last_action;
  double action_time = 0.0;
};

AppState g_app;
BITMAPINFO g_bmi{};

void set_action(AppState& app, const char* text) {
  app.last_action = text;
  app.action_time = static_cast<double>(GetTickCount64()) / 1000.0;
}

double now_seconds() { return static_cast<double>(GetTickCount64()) / 1000.0; }

void render_frame(AppState& app) {
  const auto scene = build_scene(app.params);
  const Camera cam = orbit_camera(app.yaw, app.pitch, app.distance);
  RenderSettings rs;
  rs.width = kRenderWidth;
  rs.height = kRenderHeight;
  const ULONGLONG t0 = GetTickCount64();
  const int workers = 6;
  render_cpu_threaded(*scene, cam, rs, app.rgb.data(), &app.stats, workers);
  app.last_frame_ms = static_cast<double>(GetTickCount64() - t0);
  app.dirty = false;
}

void blit(HDC dc, HWND hwnd, AppState& app) {
  RECT rc;
  GetClientRect(hwnd, &rc);
  const int w = rc.right - rc.left, h = rc.bottom - rc.top;
  // top-down BGRA for StretchDIBits
  std::vector<unsigned char> bgra(static_cast<std::size_t>(kRenderWidth) * kRenderHeight * 4);
  for (int i = 0; i < kRenderWidth * kRenderHeight; ++i) {
    bgra[i * 4 + 0] = app.rgb[i * 3 + 2];
    bgra[i * 4 + 1] = app.rgb[i * 3 + 1];
    bgra[i * 4 + 2] = app.rgb[i * 3 + 0];
    bgra[i * 4 + 3] = 255;
  }
  SetStretchBltMode(dc, HALFTONE);
  StretchDIBits(dc, 0, 0, w, h, 0, 0, kRenderWidth, kRenderHeight, bgra.data(), &g_bmi,
                DIB_RGB_COLORS, SRCCOPY);
}

void draw_hud(HDC dc, const AppState& app) {
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, RGB(235, 240, 248));
  const float r = app.params.sphere_radius;
  const float bh = app.params.box_half;
  const float k = app.params.blend_k;
  char line[256];
  std::snprintf(line, sizeof(line), "mode %d   sphere r %.2f   box %.2f   blend k %.3f", app.params.mode, r, bh, k);
  TextOutA(dc, 10, 8, line, static_cast<int>(std::strlen(line)));
  std::snprintf(line, sizeof(line), "%.1f ms/frame (software, 512x384, %s)",
                app.last_frame_ms, app.stats.field_evaluations ? "threaded" : "single");
  TextOutA(dc, 10, 26, line, static_cast<int>(std::strlen(line)));

  if (!app.last_action.empty() && now_seconds() - app.action_time < 4.0) {
    SetTextColor(dc, RGB(255, 214, 120));
    TextOutA(dc, 10, 44, app.last_action.c_str(), static_cast<int>(app.last_action.size()));
  }

  if (app.show_help) {
    SetTextColor(dc, RGB(200, 210, 225));
    const char* help[] = {
        "drag: orbit    wheel: zoom",
        "M mode   A/a sphere   B/b box   K/k blend",
        "E export OBJ+STL   S save   O reload   H hide   Esc quit",
    };
    int y = 300;
    for (const char* h : help) { TextOutA(dc, 10, y, h, static_cast<int>(std::strlen(h))); y += 18; }
  }
}

void on_key(AppState& app, WPARAM key) {
  SceneParams& p = app.params;
  switch (key) {
    case 'M': p.mode = (p.mode + 1) % 4; set_action(app, "mode changed"); break;
    case 'A': p.sphere_radius = (std::max)(0.05f, p.sphere_radius - 0.02f); set_action(app, "sphere -"); break;
    case 'a': p.sphere_radius = (std::min)(1.20f, p.sphere_radius + 0.02f); set_action(app, "sphere +"); break;
    case 'B': p.box_half = (std::max)(0.10f, p.box_half - 0.02f); set_action(app, "box -"); break;
    case 'b': p.box_half = (std::min)(1.20f, p.box_half + 0.02f); set_action(app, "box +"); break;
    case 'K': p.blend_k = (std::max)(0.001f, p.blend_k - 0.01f); set_action(app, "blend -"); break;
    case 'k': p.blend_k = (std::min)(0.60f, p.blend_k + 0.01f); set_action(app, "blend +"); break;
    case 'S': set_action(app, save_scene("scene.json", p) ? "saved scene.json" : "save FAILED"); break;
    case 'O': set_action(app, load_scene("scene.json", &p) ? "loaded scene.json" : "load FAILED"); break;
    case 'H': app.show_help = !app.show_help; break;
    case 'E': {
      const auto scene = build_scene(p);
      const Mesh mesh = surface_nets(*scene, scene_bounds(p), 96);
      const MeshStats stats = analyse(mesh);
      const bool ok = write_obj("out.obj", mesh) && write_stl("out.stl", mesh);
      char buf[256];
      std::snprintf(buf, sizeof(buf), "exported out.obj/out.stl  %zu tris, closed=%s, volume=%.3f",
                    mesh.triangle_count(), stats.closed ? "yes" : "NO", stats.volume);
      set_action(app, ok ? buf : "export FAILED");
      break;
    }
    case VK_ESCAPE: PostQuitMessage(0); break;
    default: break;
  }
  app.dirty = true;
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  static POINT last{};
  switch (msg) {
    case WM_CREATE:
      g_app.rgb.assign(static_cast<std::size_t>(3) * kRenderWidth * kRenderHeight, 0);
      std::memset(&g_bmi, 0, sizeof(g_bmi));
      g_bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
      g_bmi.bmiHeader.biWidth = kRenderWidth;
      g_bmi.bmiHeader.biHeight = -kRenderHeight;  // top-down
      g_bmi.bmiHeader.biPlanes = 1;
      g_bmi.bmiHeader.biBitCount = 32;
      g_bmi.bmiHeader.biCompression = BI_RGB;
      SetTimer(hwnd, 1, 30, nullptr);
      return 0;
    case WM_TIMER:
      if (g_app.dirty) { render_frame(g_app); InvalidateRect(hwnd, nullptr, FALSE); }
      return 0;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(hwnd, &ps);
      HDC mem = CreateCompatibleDC(dc);
      if (!g_app.dirty && !g_app.rgb.empty()) blit(mem, hwnd, g_app);
      draw_hud(mem, g_app);
      BitBlt(dc, 0, 0, 0, 0, mem, 0, 0, SRCCOPY);  // no-op placeholder
      // Real blit straight to the window DC:
      if (!g_app.rgb.empty()) blit(dc, hwnd, g_app);
      draw_hud(dc, g_app);
      DeleteDC(mem);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_LBUTTONDOWN:
      SetCapture(hwnd);
      last.x = GET_X_LPARAM(lp);
      last.y = GET_Y_LPARAM(lp);
      return 0;
    case WM_LBUTTONUP:
      ReleaseCapture();
      return 0;
    case WM_MOUSEMOVE: {
      if (!(wp & MK_LBUTTON)) return 0;
      const int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
      g_app.yaw -= (x - last.x) * 0.008f;
      g_app.pitch = (std::max)(-1.4f, (std::min)(1.4f, g_app.pitch + (y - last.y) * 0.008f));
      last.x = x;
      last.y = y;
      g_app.dirty = true;
      return 0;
    }
    case WM_MOUSEWHEEL:
      g_app.distance = (std::max)(1.2f, (std::min)(8.0f, g_app.distance - GET_WHEEL_DELTA_WPARAM(wp) * 0.0015f));
      g_app.dirty = true;
      return 0;
    case WM_KEYDOWN:
      on_key(g_app, wp);
      return 0;
    case WM_DESTROY:
      KillTimer(hwnd, 1);
      PostQuitMessage(0);
      return 0;
    default:
      return DefWindowProcA(hwnd, msg, wp, lp);
  }
}

}  // namespace

int main() {
  WNDCLASSEXA wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
  wc.lpfnWndProc = wnd_proc;
  wc.hInstance = GetModuleHandleA(nullptr);
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.lpszClassName = "PrintSDFViewer";
  if (!RegisterClassExA(&wc)) { std::fprintf(stderr, "RegisterClass failed\n"); return 1; }

  const int w = kRenderWidth + 32;
  const int h = kRenderHeight + 96;
  HWND hwnd = CreateWindowExA(0, wc.lpszClassName, "PrintSDF -- interactive SDF viewer", WS_OVERLAPPEDWINDOW,
                              CW_USEDEFAULT, CW_USEDEFAULT, w, h, nullptr, nullptr, wc.hInstance, nullptr);
  if (!hwnd) { std::fprintf(stderr, "CreateWindow failed\n"); return 1; }
  ShowWindow(hwnd, SW_SHOW);
  UpdateWindow(hwnd);

  std::printf("PrintSDF viewer running. Controls: drag=orbit, wheel=zoom, M=mode, A/B/K=params,\n");
  std::printf("E=export OBJ+STL, S=save scene.json, O=reload, H=help, Esc=quit\n");

  MSG msg;
  while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageA(&msg);
  }
  return 0;
}
