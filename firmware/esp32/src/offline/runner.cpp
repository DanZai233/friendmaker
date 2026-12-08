#include "runner.h"

#include <atomic>
#include <mutex>
#include <LittleFS.h>
#include <esp_timer.h>
#include "../protocol.h"
#include "drawing_timer.h"
#include "script.h"
#include "usb_controller.h"

namespace {
using Runner::State;
std::atomic<State> state{State::Ready};
std::atomic<unsigned> completed{0};
std::atomic<unsigned> total{0};
std::atomic<const char *> message{""};

struct Request {
  char value[64];
  bool test;
  DrawingSpeed speed;
};

QueueHandle_t queue = nullptr;
std::mutex submissionMutex;
DrawingTimer drawingTimer;
String drawingName;
uint32_t manualSession = 0;
uint32_t lastManualInput = 0;
GamepadInput manualInput;

uint64_t uptimeMs() { return uint64_t(esp_timer_get_time()) / 1000; }

void expireManualInput() {
  if (manualSession && millis() - lastManualInput >= kGamepadLeaseMs) manualSession = 0;
}

bool canContinueInput();
bool canStartInput();
UsbController transport(canStartInput, canContinueInput, [] { return state.load() == State::Paused; });
SwitchController controller(transport);

bool canContinueInput() {
  return state.load() != State::Stopping && transport.mounted();
}

bool canStartInput() {
  while (state.load() == State::Paused && transport.mounted()) delay(10);
  return canContinueInput();
}

bool waitForCanvas(uint32_t duration) {
  while (duration > 0) {
    if (!canStartInput()) return false;
    const uint32_t step = min(duration, 10u);
    delay(step);
    duration -= step;
  }
  return canContinueInput();
}

bool beginsDrawing(const String &line) {
  return line == "P" || line.startsWith("L ") || line.startsWith("DRAG ") ||
      line.startsWith("C ") || line.startsWith("PC ") ||
      (line.startsWith("BC ") && line != "BC RESET");
}

bool runScript(const char *path, DrawingSpeed speed) {
  File file = LittleFS.open(path);
  unsigned count = 0;
  if (!inspectScript(file, count).isEmpty() || !file.seek(0)) {
    message.store("Could not read a valid script.");
    return false;
  }
  total.store(count);
  controller.configureInputTiming(BUTTON_PRESS_DURATION_MS, INPUT_DELAY_MS, HOME_DURATION_MS);
  controller.setDrawingSpeed(DrawingSpeed::Script);
  controller.resetBasicPaletteTracking();
  ScriptReader reader(file);
  String line;
  String error;
  bool speedApplied = speed == DrawingSpeed::Script;

  for (;;) {
    if (!canStartInput()) return false;
    const auto result = reader.next(line);
    if (result == ScriptReader::Result::End) return true;
    if (result == ScriptReader::Result::Invalid) return false;
    if (line.isEmpty()) continue;
    // Keep the initial brush-picker navigation at the original timing.
    if (!speedApplied && beginsDrawing(line)) {
      controller.setDrawingSpeed(speed);
      speedApplied = true;
    }
    const bool ok = line.startsWith("W ") ? waitForCanvas(line.substring(2).toInt())
                                          : executeCommand(line, controller, error);
    if (!ok) {
      if (transport.mounted() && state.load() != State::Stopping) {
        Serial.printf("Draw command at line %u failed: %s\n", reader.lineNumber(), error.c_str());
        message.store("A drawing command failed. Check the UART log.");
      }
      return false;
    }
    completed.fetch_add(1);
  }
}

void worker(void *) {
  Request request{};
  while (true) {
    if (xQueueReceive(queue, &request, pdMS_TO_TICKS(8)) != pdTRUE) {
      transport.service();
      GamepadInput input;
      {
        const std::lock_guard<std::mutex> lock(submissionMutex);
        expireManualInput();
        if (!transport.mounted()) manualSession = 0;
        if (manualSession) input = manualInput;
      }
      if (transport.mounted()) transport.apply(input);
      continue;
    }
    bool success = false;
    if (request.test) {
      String error;
      controller.configureInputTiming(BUTTON_PRESS_DURATION_MS, INPUT_DELAY_MS, HOME_DURATION_MS);
      success = executeCommand(String("BTN ") + request.value, controller, error);
      if (success) completed.store(1);
    } else {
      success = runScript(request.value, request.speed);
    }
    transport.neutral();
    if (!success && !*message.load()) {
      message.store(transport.mounted() ? "Drawing did not finish." : "USB controller disconnected.");
    }
    const std::lock_guard<std::mutex> lock(submissionMutex);
    const State previous = state.load();
    drawingTimer.pause(uptimeMs());
    state.store(previous == State::Stopping ? State::Stopped : success ? State::Done : State::Failed);
  }
}

bool submit(const String &value, bool test, DrawingSpeed speed) {
  const std::lock_guard<std::mutex> lock(submissionMutex);
  expireManualInput();
  if (!queue || Runner::busy() || manualSession || !transport.mounted()) return false;
  Request request{};
  if (value.length() >= sizeof(request.value)) return false;
  value.toCharArray(request.value, sizeof(request.value));
  request.test = test;
  request.speed = speed;
  completed.store(0);
  total.store(test ? 1 : 0);
  message.store("");
  drawingTimer.reset();
  drawingName.clear();
  if (!test) {
    const char *name = strrchr(request.value, '/');
    drawingName = name ? name + 1 : request.value;
    drawingTimer.resume(uptimeMs());
  }
  state.store(test ? State::Testing : State::Running);
  if (xQueueSend(queue, &request, 0) == pdTRUE) return true;
  drawingTimer.pause(uptimeMs());
  message.store("Internal task queue unavailable.");
  state.store(State::Failed);
  return false;
}
}

void Runner::begin(bool native) {
  transport.setNative(native);
  controller.begin();
  queue = xQueueCreate(1, sizeof(Request));
  if (!queue || xTaskCreate(worker, "offline_drawing", 8192, nullptr, 2, nullptr) != pdPASS) {
    if (queue) vQueueDelete(queue);
    queue = nullptr;
    message.store("Could not start the drawing task.");
    state.store(State::Failed);
  }
}

bool Runner::nativeGamepad() { return transport.native(); }

bool Runner::manualActive() {
  const std::lock_guard<std::mutex> lock(submissionMutex);
  expireManualInput();
  return manualSession != 0;
}

bool Runner::setManualInput(uint32_t session, const GamepadInput &input) {
  const std::lock_guard<std::mutex> lock(submissionMutex);
  expireManualInput();
  if (!session || !queue || busy() || !transport.mounted() || (manualSession && manualSession != session)) {
    return false;
  }
  manualSession = session;
  lastManualInput = millis();
  manualInput = input;
  return true;
}

void Runner::releaseManualInput(uint32_t session) {
  const std::lock_guard<std::mutex> lock(submissionMutex);
  if (session == manualSession) manualSession = 0;
}

bool Runner::online() { return transport.mounted(); }

bool Runner::busy() {
  const auto current = state.load();
  return current == State::Running || current == State::Paused ||
      current == State::Stopping || current == State::Testing;
}

Runner::Status Runner::status() {
  const std::lock_guard<std::mutex> lock(submissionMutex);
  return {state.load(), completed.load(), total.load(), message.load(), drawingName, drawingTimer.elapsed(uptimeMs())};
}

const char *Runner::stateName(State current) {
  switch (current) {
    case State::Ready: return "ready";
    case State::Running: return "running";
    case State::Paused: return "paused";
    case State::Stopping: return "stopping";
    case State::Done: return "done";
    case State::Stopped: return "stopped";
    case State::Failed: return "failed";
    case State::Testing: return "testing";
  }
  return "failed";
}

bool Runner::start(const String &path, DrawingSpeed speed) { return submit(path, false, speed); }

bool Runner::test(const String &button) {
  if (button != "LR" && button != "A" && button != "DLEFT" && button != "DRIGHT" &&
      button != "DUP" && button != "DDOWN") return false;
  return submit(button, true, DrawingSpeed::Script);
}

bool Runner::pause() {
  const std::lock_guard<std::mutex> lock(submissionMutex);
  if (state.load() != State::Running) return false;
  drawingTimer.pause(uptimeMs());
  state.store(State::Paused);
  return true;
}

bool Runner::resume() {
  const std::lock_guard<std::mutex> lock(submissionMutex);
  if (state.load() != State::Paused) return false;
  drawingTimer.resume(uptimeMs());
  state.store(State::Running);
  return true;
}

bool Runner::stop() {
  const std::lock_guard<std::mutex> lock(submissionMutex);
  const State previous = state.load();
  if (previous != State::Running && previous != State::Paused && previous != State::Testing) return false;
  state.store(State::Stopping);
  return true;
}
