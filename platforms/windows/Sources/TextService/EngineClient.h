// The text service's connection to the engine server. Requests block the
// app's thread, so each wait for a reply is bounded; without a server, keys go
// to the app as if no input method were active.
#pragma once

#include <windows.h>

#include <optional>
#include <string>
#include <utility>

#include "Common/Protocol.h"
#include "Common/Win.h"

namespace ProjectKey {

class EngineClient {
 public:
  explicit EngineClient(std::wstring pipeName = PipeName()) : pipeName_(std::move(pipeName)) {}
  ~EngineClient() {
    disconnect();
    if (event_) CloseHandle(event_);
  }
  std::optional<Protocol::Reply> send(const Protocol::Message& message);
  void disconnect();
  // Whether a new connection was opened since the last call. Each connection
  // is a new session on the server, which knows nothing of a composition the
  // old one left in the document.
  bool takeNewSession() { return std::exchange(newSession_, false); }
  // The connected server's process, or 0.
  DWORD serverProcess() const {
    ULONG server = 0;
    return pipe_ != INVALID_HANDLE_VALUE && GetNamedPipeServerProcessId(pipe_, &server) ? server : 0;
  }

 private:
  bool connect();
  std::optional<std::string> transact(const std::string& request, DWORD timeoutMs);

  std::wstring pipeName_;  // the server's; a test serves its own
  bool stalled_ = false;   // the last wait ran out and no reply has come since
  bool timedOut_ = false;  // why the last transact failed
  HANDLE pipe_ = INVALID_HANDLE_VALUE;
  HANDLE event_ = nullptr;
  DWORD lastLaunch_ = 0;
  bool launchFailed_ = false;  // the last server started never served its pipe
  bool newSession_ = false;
};

}  // namespace ProjectKey
