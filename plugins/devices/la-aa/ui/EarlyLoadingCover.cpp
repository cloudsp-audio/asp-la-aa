#include "EarlyLoadingCover.h"

#if JUCE_WINDOWS

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace {

constexpr wchar_t className[] = L"ASPEarlyLoadingCover";
constexpr int stripRows = 32;

HINSTANCE moduleHandle() {
  return static_cast<HINSTANCE>(juce::Process::getCurrentModuleInstanceHandle());
}

// Catmull-Rom taps for one destination pixel, pixel centres aligned.
struct Taps {
  int index[4];
  float weight[4];
};

Taps cubicTaps(int destination, int destinationSize, int sourceSize) {
  const double position =
      (destination + 0.5) * sourceSize / destinationSize - 0.5;
  const int base = static_cast<int>(std::floor(position));
  const float t = static_cast<float>(position - base);
  const float t2 = t * t;
  const float t3 = t2 * t;
  Taps taps{};
  taps.weight[0] = 0.5f * (-t3 + 2.0f * t2 - t);
  taps.weight[1] = 0.5f * (3.0f * t3 - 5.0f * t2 + 2.0f);
  taps.weight[2] = 0.5f * (-3.0f * t3 + 4.0f * t2 + t);
  taps.weight[3] = 0.5f * (t3 - t2);
  for (int k = 0; k < 4; ++k)
    taps.index[k] = std::clamp(base - 1 + k, 0, sourceSize - 1);
  return taps;
}

LRESULT CALLBACK coverWindowProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK watchWindowCreation(int, WPARAM, LPARAM);

} // namespace

struct EarlyLoadingCover::Impl {
  Impl(juce::Component &editorToCover, bool scaleByDpi)
      : editor(editorToCover), scaleByWindowDpi(scaleByDpi) {}

  ~Impl() {
    stopWatching();
    destroyWindow();
  }

  bool readBmp(const std::uint8_t *data, std::size_t size);
  void startWatching();
  void stopWatching();
  void moveBelowEditorWindow();
  void show(HWND parent);
  void paint(HDC dc, const RECT &area);
  void destroyWindow();

  juce::Component &editor;
  const bool scaleByWindowDpi;
  int sourceWidth = 0;
  int sourceHeight = 0;
  std::vector<float> source;  // B, G, R per pixel, top row first
  std::vector<float> rows;    // source rows stretched to the window width; B, G, R, A
  std::vector<std::uint8_t> strip;
  HWND window = nullptr;
  int width = 0;
  int height = 0;
};

namespace {

// Message thread only: the hook is thread-local and set from the editor's constructor.
HHOOK creationHook = nullptr;
std::vector<EarlyLoadingCover::Impl *> waitingCovers;
bool creatingCoverWindow = false;

bool isEmbeddedJuceWindow(const CREATESTRUCTW &create) {
  return create.hwndParent != nullptr && (create.style & WS_CHILD) != 0 &&
         create.hInstance == moduleHandle();
}

// The peer under construction registers itself last in JUCE's peer list before it
// creates its window, so it tells which editor this window belongs to.
EarlyLoadingCover::Impl *coverForNewestPeer() {
  const int peers = juce::ComponentPeer::getNumPeers();
  if (peers == 0)
    return nullptr;
  auto *peer = juce::ComponentPeer::getPeer(peers - 1);
  if (peer == nullptr)
    return nullptr;
  for (auto *cover : waitingCovers)
    if (cover->editor.getTopLevelComponent() == &peer->getComponent())
      return cover;
  return nullptr;
}

LRESULT CALLBACK watchWindowCreation(int code, WPARAM wParam, LPARAM lParam) {
  const LRESULT result = CallNextHookEx(nullptr, code, wParam, lParam);
  if (code != HCBT_CREATEWND || result != 0 || creatingCoverWindow)
    return result;
  const auto *create = reinterpret_cast<CBT_CREATEWNDW *>(lParam)->lpcs;
  if (create == nullptr || !isEmbeddedJuceWindow(*create))
    return result;
  if (auto *cover = coverForNewestPeer()) {
    cover->stopWatching();
    cover->show(create->hwndParent);
  }
  return result;
}

LRESULT CALLBACK coverWindowProc(HWND window, UINT message, WPARAM wParam,
                                 LPARAM lParam) {
  auto *cover = reinterpret_cast<EarlyLoadingCover::Impl *>(
      GetWindowLongPtrW(window, GWLP_USERDATA));
  switch (message) {
  case WM_NCCREATE:
    SetWindowLongPtrW(window, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(
                          reinterpret_cast<CREATESTRUCTW *>(lParam)->lpCreateParams));
    break;
  case WM_NCHITTEST:
    return HTTRANSPARENT;
  case WM_ERASEBKGND:
    return 1;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    if (HDC dc = BeginPaint(window, &ps)) {
      if (cover != nullptr)
        cover->paint(dc, ps.rcPaint);
      EndPaint(window, &ps);
    }
    return 0;
  }
  case WM_NCDESTROY:
    // The host may destroy its window, and ours with it, before the editor goes.
    if (cover != nullptr)
      cover->window = nullptr;
    SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    break;
  default:
    break;
  }
  return DefWindowProcW(window, message, wParam, lParam);
}

bool registerCoverClass() {
  WNDCLASSEXW windowClass{};
  windowClass.cbSize = sizeof(windowClass);
  windowClass.lpfnWndProc = coverWindowProc;
  windowClass.hInstance = moduleHandle();
  windowClass.lpszClassName = className;
  return RegisterClassExW(&windowClass) != 0 ||
         GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

} // namespace

bool EarlyLoadingCover::Impl::readBmp(const std::uint8_t *data, std::size_t size) {
  BITMAPFILEHEADER file{};
  BITMAPINFOHEADER info{};
  if (data == nullptr || size < sizeof(file) + sizeof(info))
    return false;
  std::memcpy(&file, data, sizeof(file));
  std::memcpy(&info, data + sizeof(file), sizeof(info));
  const bool bottomUp = info.biHeight > 0;
  const int w = info.biWidth;
  const int h = bottomUp ? info.biHeight : -info.biHeight;
  if (file.bfType != 0x4D42 || info.biBitCount != 24 ||
      info.biCompression != BI_RGB || w <= 0 || h <= 0 || w > 1024 || h > 1024)
    return false;
  const std::size_t stride = (static_cast<std::size_t>(w) * 3 + 3) & ~std::size_t{3};
  if (file.bfOffBits > size || size - file.bfOffBits < stride * h)
    return false;
  sourceWidth = w;
  sourceHeight = h;
  source.resize(static_cast<std::size_t>(w) * h * 3);
  for (int y = 0; y < h; ++y) {
    const auto *row = data + file.bfOffBits + stride * (bottomUp ? h - 1 - y : y);
    std::transform(row, row + w * 3, source.begin() + static_cast<std::ptrdiff_t>(y) * w * 3,
                   [](std::uint8_t value) { return static_cast<float>(value); });
  }
  return true;
}

namespace {

// JUCE extracts the module's icon right before creating its first window; cold, the
// shell needs about 40 ms for it. Doing it once here takes that off the attach path.
void warmUpIconExtraction() {
  static bool done = false;
  if (std::exchange(done, true))
    return;
  wchar_t path[MAX_PATH] = {};
  WORD index = 0;
  if (GetModuleFileNameW(moduleHandle(), path, MAX_PATH) == 0)
    return;
  if (HICON icon = ExtractAssociatedIconW(moduleHandle(), path, &index))
    DestroyIcon(icon);
}

} // namespace

void EarlyLoadingCover::Impl::startWatching() {
  warmUpIconExtraction();
  if (creationHook == nullptr)
    creationHook = SetWindowsHookExW(WH_CBT, watchWindowCreation, nullptr,
                                      GetCurrentThreadId());
  if (creationHook != nullptr)
    waitingCovers.push_back(this);
}

void EarlyLoadingCover::Impl::stopWatching() {
  const auto found = std::find(waitingCovers.begin(), waitingCovers.end(), this);
  if (found == waitingCovers.end())
    return;
  waitingCovers.erase(found);
  if (waitingCovers.empty() && creationHook != nullptr) {
    UnhookWindowsHookEx(creationHook);
    creationHook = nullptr;
  }
}

// Windows links JUCE's new window below the cover. Once it exists, and before the
// wrapper shows it, the cover goes to the bottom: JUCE's window must be the one
// hosts and Windows find on top.
void EarlyLoadingCover::Impl::moveBelowEditorWindow() {
  if (window != nullptr)
    SetWindowPos(window, HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void EarlyLoadingCover::Impl::show(HWND parent) {
  auto &top = *editor.getTopLevelComponent();
  const double windowScale = scaleByWindowDpi ? GetDpiForWindow(parent) / 96.0 : 1.0;
  const double scale = windowScale * top.getDesktopScaleFactor();
  width = juce::roundToInt(top.getWidth() * scale);
  height = juce::roundToInt(top.getHeight() * scale);
  if (width <= 0 || height <= 0 || width > 16384 || height > 16384)
    return;

  // The fourth value is alpha: opaque, since DWM may read it from the host's surface.
  rows.assign(static_cast<std::size_t>(sourceHeight) * width * 4, 255.0f);
  for (int x = 0; x < width; ++x) {
    const Taps taps = cubicTaps(x, width, sourceWidth);
    for (int y = 0; y < sourceHeight; ++y)
      for (int channel = 0; channel < 3; ++channel) {
        float sum = 0.0f;
        for (int k = 0; k < 4; ++k)
          sum += taps.weight[k] *
                 source[(static_cast<std::size_t>(y) * sourceWidth + taps.index[k]) * 3 + channel];
        rows[(static_cast<std::size_t>(y) * width + x) * 4 + channel] = sum;
      }
  }

  if (!registerCoverClass())
    return;
  // Created inside JUCE's own CreateWindowEx, so the thread already has the DPI
  // awareness JUCE chose for its window; ours matches it.
  creatingCoverWindow = true;
  window = CreateWindowExW(WS_EX_NOPARENTNOTIFY, className, L"",
                           WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, width,
                           height, parent, nullptr, moduleHandle(), this);
  creatingCoverWindow = false;
  if (window == nullptr)
    return;
  // Painted now: the message thread stays blocked until JUCE's renderer is ready.
  UpdateWindow(window);
  GdiFlush();
}

void EarlyLoadingCover::Impl::paint(HDC dc, const RECT &area) {
  const int first = std::max(0, static_cast<int>(area.top));
  const int end = std::min(height, static_cast<int>(area.bottom));
  const std::size_t rowValues = static_cast<std::size_t>(width) * 4;
  strip.resize(rowValues * stripRows);
  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = width;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;
  for (int top = first; top < end; top += stripRows) {
    const int count = std::min(stripRows, end - top);
    for (int row = 0; row < count; ++row) {
      const Taps taps = cubicTaps(top + row, height, sourceHeight);
      const float *r0 = rows.data() + taps.index[0] * rowValues;
      const float *r1 = rows.data() + taps.index[1] * rowValues;
      const float *r2 = rows.data() + taps.index[2] * rowValues;
      const float *r3 = rows.data() + taps.index[3] * rowValues;
      std::uint8_t *__restrict out = strip.data() + row * rowValues;
      // Written so the compiler vectorizes it (about 1 ms per 1000x316 window).
      for (std::size_t i = 0; i < rowValues; ++i) {
        const float value = taps.weight[0] * r0[i] + taps.weight[1] * r1[i] +
                            taps.weight[2] * r2[i] + taps.weight[3] * r3[i];
        const float clamped = value < 0.0f ? 0.0f : (value > 255.0f ? 255.0f : value);
        out[i] = static_cast<std::uint8_t>(static_cast<int>(clamped + 0.5f));
      }
    }
    info.bmiHeader.biHeight = -count;
    SetDIBitsToDevice(dc, 0, top, static_cast<DWORD>(width), static_cast<DWORD>(count),
                      0, 0, 0, static_cast<UINT>(count), strip.data(), &info,
                      DIB_RGB_COLORS);
  }
}

void EarlyLoadingCover::Impl::destroyWindow() {
  if (window != nullptr) {
    SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    if (GetWindowThreadProcessId(window, nullptr) == GetCurrentThreadId())
      DestroyWindow(window);
    else
      PostMessageW(window, WM_CLOSE, 0, 0);
    window = nullptr;
  }
  // Fails harmlessly while another instance's cover still uses the class.
  UnregisterClassW(className, moduleHandle());
}

EarlyLoadingCover::EarlyLoadingCover(juce::Component &editor, const void *bmp,
                                     std::size_t bmpSize, bool scaleByWindowDpi)
    : impl(std::make_unique<Impl>(editor, scaleByWindowDpi)) {
  auto *messageManager = juce::MessageManager::getInstanceWithoutCreating();
  if (messageManager != nullptr && messageManager->isThisTheMessageThread() &&
      impl->readBmp(static_cast<const std::uint8_t *>(bmp), bmpSize))
    impl->startWatching();
}

EarlyLoadingCover::~EarlyLoadingCover() = default;

void EarlyLoadingCover::editorWindowCreated() {
  impl->stopWatching();
  impl->moveBelowEditorWindow();
}

#else

struct EarlyLoadingCover::Impl {};

EarlyLoadingCover::EarlyLoadingCover(juce::Component &, const void *, std::size_t,
                                     bool) {}
EarlyLoadingCover::~EarlyLoadingCover() = default;
void EarlyLoadingCover::editorWindowCreated() {}

#endif
