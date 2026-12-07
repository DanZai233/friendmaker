#pragma once

#include <FS.h>

constexpr size_t kMaxScriptBytes = 2 * 1024 * 1024;

class ScriptReader {
 public:
  enum class Result { Line, End, Invalid };
  explicit ScriptReader(File &file) : file_(file) {}
  Result next(String &line);
  unsigned lineNumber() const { return lineNumber_; }

 private:
  File &file_;
  uint8_t buffer_[1024];
  size_t nextByte_ = 0;
  size_t bytesRead_ = 0;
  unsigned lineNumber_ = 0;
};

bool validDrawingCommand(const String &line);
String inspectScript(File &file, unsigned &count);
