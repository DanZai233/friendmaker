#include "script.h"

#include <limits.h>
#include "../config.h"
#include "../controller.h"

namespace {
constexpr size_t kMaxCommandLength = 80;

bool integer(const char *token, int low, int high) {
  if (!token || !*token) return false;
  const char *digit = *token == '-' ? token + 1 : token;
  if (!*digit || strlen(digit) > 6) return false;
  for (; *digit; ++digit) if (*digit < '0' || *digit > '9') return false;
  const long value = strtol(token, nullptr, 10);
  return value >= low && value <= high;
}

bool button(const char *token) {
  constexpr const char *buttons[] = {
    "A", "B", "X", "Y", "L", "R", "ZL", "ZR", "+", "-", "PLUS", "MINUS",
    "HOME", "CAPTURE", "CAP", "LS", "RS", "L3", "R3", "DUP", "DDOWN",
    "DLEFT", "DRIGHT", "UP", "DOWN", "LEFT", "RIGHT", "LR", "L+R",
  };
  for (const char *name : buttons) if (strcmp(token, name) == 0) return true;
  return false;
}

bool color(const char *token) {
  if (*token == '#') ++token;
  if (strlen(token) != 6) return false;
  for (; *token; ++token) if (!isxdigit(static_cast<unsigned char>(*token))) return false;
  return true;
}
}

ScriptReader::Result ScriptReader::next(String &line) {
  char text[kMaxCommandLength + 1];
  size_t size = 0;
  bool endedLine = false;
  bool sawCr = false;

  for (;;) {
    if (nextByte_ == bytesRead_) {
      const size_t read = file_.read(buffer_, sizeof(buffer_));
      if (!read) {
        if (file_.position() < file_.size()) return Result::Invalid;
        break;
      }
      if (read > sizeof(buffer_)) return Result::Invalid;
      bytesRead_ = read;
      nextByte_ = 0;
    }
    const uint8_t value = buffer_[nextByte_++];
    if (value == '\n') {
      endedLine = true;
      break;
    }
    if (value == '\r' && !sawCr) {
      sawCr = true;
      continue;
    }
    if (sawCr || value < 0x20 || value > 0x7e || size == kMaxCommandLength) {
      ++lineNumber_;
      return Result::Invalid;
    }
    text[size++] = char(value);
  }
  if (!endedLine && size == 0 && !sawCr) return Result::End;
  text[size] = '\0';
  ++lineNumber_;
  line = text;
  if (line.length() != size) return Result::Invalid;
  line.trim();
  return Result::Line;
}

bool validDrawingCommand(const String &line) {
  if (line.isEmpty() || line == "P" || line == "H" || line == "E" || line == "BC RESET") return true;
  const char *tokens[5] = {};
  char buffer[kMaxCommandLength + 1];
  if (line.length() > kMaxCommandLength || line.indexOf("  ") >= 0) return false;
  line.toCharArray(buffer, sizeof(buffer));
  char *context = nullptr;
  unsigned count = 0;
  for (char *part = strtok_r(buffer, " ", &context); part; part = strtok_r(nullptr, " ", &context)) {
    if (count == 5) return false;
    tokens[count++] = part;
  }

  const auto op = [&](const char *name) { return strcmp(tokens[0], name) == 0; };
  const auto range = [&](unsigned i, int low, int high) { return integer(tokens[i], low, high); };
  if (op("CFG")) return count == 5 && strcmp(tokens[1], "INPUT") == 0 &&
      range(2, 1, 60000) && range(3, 1, 60000) && range(4, 1, 60000);
  if (op("M")) return count == 3 && range(1, -256, 256) && range(2, -256, 256);
  if (op("DRAG")) return count == 2 && validDragDirections(tokens[1]);
  if (op("L")) {
    if ((count != 3 && count != 4) || !range(1, -256, 256) || !range(2, -256, 256)) return false;
    return ((atoi(tokens[1]) == 0) != (atoi(tokens[2]) == 0)) && (count == 3 || range(3, 1, 255));
  }
  if (op("STICK")) return count == 4 && range(1, -1, 1) && range(2, -1, 1) &&
      (atoi(tokens[1]) || atoi(tokens[2])) && range(3, 1, 60000);
  if (op("BTN")) return count == 2 && button(tokens[1]);
  if (op("W")) return count == 2 && range(1, 0, 60000);
  if (op("C")) return count == 2 && range(1, 0, COLOR_PALETTE_SLOT_COUNT - 1);
  if (op("PC")) return count == 3 && range(1, 0, COLOR_PALETTE_SLOT_COUNT - 1) && color(tokens[2]);
  if (op("BC")) return count == 4 && range(1, 0, COLOR_PALETTE_SLOT_COUNT - 1) &&
      range(2, 0, BASIC_COLOR_GRID_ROWS - 1) && range(3, 0, BASIC_COLOR_GRID_COLS - 1);
  return false;
}

String inspectScript(File &file, unsigned &count) {
  count = 0;
  if (!file || !file.size() || file.size() > kMaxScriptBytes) return "Invalid script size.";
  ScriptReader reader(file);
  String line;
  for (;;) {
    const auto result = reader.next(line);
    if (result == ScriptReader::Result::End) break;
    if (result == ScriptReader::Result::Invalid || !validDrawingCommand(line)) {
      return String("Invalid drawing command on line ") + reader.lineNumber();
    }
    if (!line.isEmpty()) ++count;
  }
  return count ? String() : String("The script is empty.");
}
