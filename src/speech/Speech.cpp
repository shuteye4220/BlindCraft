// SPDX-License-Identifier: MIT
#include "Speech.h"

#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

#include "../core/CmdLine.h"
#include "../core/Text.h"
#include "../platform/Win.h"
#include "../platform/Wine.h"

#include <objbase.h>
#include <sapi.h>

namespace bc {

namespace {

template <class Fn>
Fn proc(HMODULE m, const char* name) {
  return m ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr;
}

// ---------------------------------------------------------------- NVDA
class NvdaBackend : public SpeechBackend {
  using TestFn = unsigned long(WINAPI*)();
  using TextFn = unsigned long(WINAPI*)(const wchar_t*);
  using CancelFn = unsigned long(WINAPI*)();

 public:
  const char* id() const override { return "nvda"; }
  const char* label() const override { return "NVDA"; }
  bool init() override {
    if (!dll_) {
      dll_ = loadLocalLibrary("nvdaControllerClient.dll");
      test_ = proc<TestFn>(dll_, "nvdaController_testIfRunning");
      speak_ = proc<TextFn>(dll_, "nvdaController_speakText");
      cancel_ = proc<CancelFn>(dll_, "nvdaController_cancelSpeech");
      braille_ = proc<TextFn>(dll_, "nvdaController_brailleMessage");
    }
    return present();
  }
  bool present() override { return test_ && speak_ && test_() == 0; }
  std::string status() override {
    const bool running = FindWindowW(L"wxWindowClassNR", L"NVDA") != nullptr;
    if (!dll_) return running ? "NVDA is running, but nvdaControllerClient.dll is missing or could not be loaded" : "not running";
    if (!test_ || !speak_) return "nvdaControllerClient.dll lacks the expected functions";
    const unsigned long rc = test_();
    if (rc == 0) return "running";
    return (running ? "NVDA window found but controller says not running, code " : "not running, code ") + std::to_string(rc);
  }
  void speak(const std::string& t, bool interrupt) override {
    if (!speak_) return;
    if (interrupt && cancel_) cancel_();
    speak_(widen(t).c_str());
  }
  void stop() override {
    if (cancel_) cancel_();
  }
  void braille(const std::string& t) override {
    if (braille_) braille_(widen(t).c_str());
  }

 private:
  HMODULE dll_ = nullptr;
  TestFn test_ = nullptr;
  TextFn speak_ = nullptr;
  CancelFn cancel_ = nullptr;
  TextFn braille_ = nullptr;
};

// ---------------------------------------------------------------- JAWS
// JAWS's own COM interface (FreedomSci.JawsApi), used through IDispatch so
// no JAWS SDK is needed. Only used while JAWS is actually running.
class JawsBackend : public SpeechBackend {
 public:
  const char* id() const override { return "jaws"; }
  const char* label() const override { return "JAWS"; }
  bool init() override {
    if (!api_ && running()) {
      CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
      CLSID clsid;
      if (SUCCEEDED(CLSIDFromProgID(L"FreedomSci.JawsApi", &clsid)) &&
          SUCCEEDED(CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER | CLSCTX_LOCAL_SERVER, IID_IDispatch,
                                     reinterpret_cast<void**>(&api_)))) {
        sayId_ = dispId(L"SayString");
        stopId_ = dispId(L"StopSpeech");
        if (sayId_ == DISPID_UNKNOWN) {
          api_->Release();
          api_ = nullptr;
        }
      }
    }
    return present();
  }
  bool present() override { return api_ && running(); }
  std::string status() override {
    if (!running()) return "not running";
    return api_ ? "running" : "JAWS is running, but its FreedomSci.JawsApi interface could not be created";
  }
  void speak(const std::string& t, bool interrupt) override {
    if (!api_) return;
    BSTR text = SysAllocString(widen(t).c_str());
    VARIANT args[2];
    // IDispatch arguments go in reverse order: (text, flush).
    VariantInit(&args[0]);
    args[0].vt = VT_BOOL;
    args[0].boolVal = interrupt ? VARIANT_TRUE : VARIANT_FALSE;
    VariantInit(&args[1]);
    args[1].vt = VT_BSTR;
    args[1].bstrVal = text;
    DISPPARAMS p{args, nullptr, 2, 0};
    VARIANT result;
    VariantInit(&result);
    api_->Invoke(sayId_, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &p, &result, nullptr, nullptr);
    VariantClear(&result);
    SysFreeString(text);
  }
  void stop() override {
    if (!api_ || stopId_ == DISPID_UNKNOWN) return;
    DISPPARAMS p{nullptr, nullptr, 0, 0};
    api_->Invoke(stopId_, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &p, nullptr, nullptr, nullptr);
  }
  void shutdown() override {
    if (api_) api_->Release();
    api_ = nullptr;
  }

 private:
  static bool running() { return FindWindowW(L"JFWUI2", nullptr) != nullptr; }
  DISPID dispId(const wchar_t* name) {
    DISPID id = DISPID_UNKNOWN;
    LPOLESTR n = const_cast<LPOLESTR>(name);
    if (FAILED(api_->GetIDsOfNames(IID_NULL, &n, 1, LOCALE_USER_DEFAULT, &id))) id = DISPID_UNKNOWN;
    return id;
  }
  IDispatch* api_ = nullptr;
  DISPID sayId_ = DISPID_UNKNOWN, stopId_ = DISPID_UNKNOWN;
};

// ---------------------------------------------------------------- Tolk
class TolkBackend : public SpeechBackend {
  using VoidFn = void(__cdecl*)();
  using BoolFn = bool(__cdecl*)();
  using TrySapiFn = void(__cdecl*)(bool);
  using OutputFn = bool(__cdecl*)(const wchar_t*, bool);
  using DetectFn = const wchar_t*(__cdecl*)();

 public:
  const char* id() const override { return "tolk"; }
  const char* label() const override { return "Tolk"; }
  bool init() override {
    if (!dll_) {
      dll_ = loadLocalLibrary("Tolk.dll");
      load_ = proc<VoidFn>(dll_, "Tolk_Load");
      unload_ = proc<VoidFn>(dll_, "Tolk_Unload");
      trySapi_ = proc<TrySapiFn>(dll_, "Tolk_TrySAPI");
      detect_ = proc<DetectFn>(dll_, "Tolk_DetectScreenReader");
      speak_ = proc<OutputFn>(dll_, "Tolk_Speak");
      braille_ = proc<OutputFn>(dll_, "Tolk_Braille");
      silence_ = proc<BoolFn>(dll_, "Tolk_Silence");
      if (load_ && speak_) {
        if (trySapi_) trySapi_(false);  // SAPI has its own backend
        load_();
        loaded_ = true;
      }
    }
    return present();
  }
  bool present() override { return loaded_ && detect_ && detect_() != nullptr; }
  void speak(const std::string& t, bool interrupt) override {
    if (loaded_) speak_(widen(t).c_str(), interrupt);
  }
  void stop() override {
    if (loaded_ && silence_) silence_();
  }
  void braille(const std::string& t) override {
    if (loaded_ && braille_) braille_(widen(t).c_str(), false);
  }
  void shutdown() override {
    if (loaded_ && unload_) unload_();
    loaded_ = false;
  }

 private:
  HMODULE dll_ = nullptr;
  bool loaded_ = false;
  VoidFn load_ = nullptr, unload_ = nullptr;
  TrySapiFn trySapi_ = nullptr;
  DetectFn detect_ = nullptr;
  OutputFn speak_ = nullptr, braille_ = nullptr;
  BoolFn silence_ = nullptr;
};

// ---------------------------------------------------------------- ZDSR
// ZDSRAPI.dll comes with the screen reader, so it is loaded from where ZDSR is
// installed. A copy next to BlindCraft.exe wins, for a portable ZDSR.
HMODULE loadZdsrApi() {
  if (HMODULE m = loadLocalLibrary("ZDSRAPI.dll")) return m;
  wchar_t dir[MAX_PATH * 2] = {};
  DWORD size = sizeof(dir);
  // BlindCraft is 32-bit, so this reads the WOW6432Node key ZDSR writes.
  if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\zhiduo\\zdsr", L"path", RRF_RT_REG_SZ, nullptr, dir, &size) !=
      ERROR_SUCCESS)
    return nullptr;
  const std::string file = joinPath(narrow(dir), "ZDSRAPI.dll");
  if (!fileExists(file)) return nullptr;
  return LoadLibraryExW(widen(file).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
}

class ZdsrBackend : public SpeechBackend {
  using InitFn = int(WINAPI*)(int, const wchar_t*, BOOL);
  using SpeakFn = int(WINAPI*)(const wchar_t*, BOOL);
  using StateFn = int(WINAPI*)();
  using StopFn = void(WINAPI*)();

 public:
  const char* id() const override { return "zdsr"; }
  const char* label() const override { return "ZDSR"; }
  bool init() override {
    if (!dll_) {
      dll_ = loadZdsrApi();
      init_ = proc<InitFn>(dll_, "InitTTS");
      speak_ = proc<SpeakFn>(dll_, "Speak");
      state_ = proc<StateFn>(dll_, "GetSpeakState");
      stop_ = proc<StopFn>(dll_, "StopSpeak");
    }
    // InitTTS only succeeds while ZDSR is running, so it is tried again each
    // time BlindCraft looks for a screen reader.
    // Channel 0 = the screen reader's own voice; key presses interrupt.
    if (!ok_ && init_ && speak_) {
      code_ = init_(0, L"default", TRUE);
      ok_ = code_ == 0;
    }
    return present();
  }
  bool present() override {
    if (!ok_) return false;
    // 3 = speaking, 4 = silent; anything else means ZDSR can't speak.
    const int state = state_ ? state_() : 4;
    return state == 3 || state == 4;
  }
  std::string status() override {
    if (!dll_) return "not installed (no ZDSRAPI.dll)";
    if (!init_ || !speak_) return "ZDSRAPI.dll lacks the expected functions";
    if (ok_) return present() ? "running" : "not running any more";
    return "not running, code " + std::to_string(code_);
  }
  void speak(const std::string& t, bool interrupt) override {
    if (ok_) speak_(widen(t).c_str(), interrupt ? TRUE : FALSE);
  }
  void stop() override {
    if (ok_ && stop_) stop_();
  }

 private:
  HMODULE dll_ = nullptr;
  bool ok_ = false;
  int code_ = 0;
  InitFn init_ = nullptr;
  SpeakFn speak_ = nullptr;
  StateFn state_ = nullptr;
  StopFn stop_ = nullptr;
};

// ---------------------------------------------------------------- Boy
void WINAPI boyDone(int) {}

class BoyBackend : public SpeechBackend {
  using InitFn = int(WINAPI*)(const wchar_t*);
  using SpeakFn = int(WINAPI*)(const wchar_t*, bool, bool, bool, void(WINAPI*)(int));
  using StopFn = int(WINAPI*)(bool);
  using RunningFn = bool(WINAPI*)();
  using UninitFn = void(WINAPI*)();

 public:
  const char* id() const override { return "boy"; }
  const char* label() const override { return "Boy"; }
  bool init() override {
    if (!dll_) {
      dll_ = loadLocalLibrary("BoyCtrl.dll");
      auto initFn = proc<InitFn>(dll_, "BoyCtrlInitialize");
      speak_ = proc<SpeakFn>(dll_, "BoyCtrlSpeak");
      stop_ = proc<StopFn>(dll_, "BoyCtrlStopSpeaking");
      running_ = proc<RunningFn>(dll_, "BoyCtrlIsReaderRunning");
      uninit_ = proc<UninitFn>(dll_, "BoyCtrlUninitialize");
      if (initFn && speak_) ok_ = initFn(nullptr) == 0;
    }
    return present();
  }
  bool present() override { return ok_ && (!running_ || running_()); }
  void speak(const std::string& t, bool interrupt) override {
    if (!ok_) return;
    // (text, use secondary voice, append to queue, allow key to stop, done)
    speak_(widen(t).c_str(), false, !interrupt, true, &boyDone);
  }
  void stop() override {
    if (ok_ && stop_) stop_(false);
  }
  void shutdown() override {
    if (ok_ && uninit_) uninit_();
    ok_ = false;
  }

 private:
  HMODULE dll_ = nullptr;
  bool ok_ = false;
  SpeakFn speak_ = nullptr;
  StopFn stop_ = nullptr;
  RunningFn running_ = nullptr;
  UninitFn uninit_ = nullptr;
};

// ---------------------------------------------------------------- speech-dispatcher (Wine)
// Runs the host's spd-say directly (Wine can start Linux programs). Arguments
// are quoted with CommandLineToArgvW rules and preceded by "--", so a chat
// message can never become an option, and no shell is involved.
//
// Starting a process takes milliseconds, and in BWAPI client mode StarCraft
// waits for BlindCraft every frame, so all of this happens on a worker
// thread. Only the newest message is kept while the worker is busy.
class SpeechdBackend : public SpeechBackend {
 public:
  ~SpeechdBackend() override { shutdown(); }
  const char* id() const override { return "speechd"; }
  const char* label() const override { return "Speech Dispatcher"; }
  bool init() override {
    if (!checked_) {
      checked_ = true;
      if (isWine()) exe_ = wineDosPath("/usr/bin/spd-say");
      if (!exe_.empty() && !fileExists(exe_)) exe_.clear();
      if (!exe_.empty()) worker_ = std::thread([this] { loop(); });
    }
    return present();
  }
  bool present() override { return !exe_.empty(); }
  void speak(const std::string& t, bool interrupt) override {
    if (exe_.empty()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (interrupt) {
      queue_.clear();
      cancel_ = true;
    }
    if (queue_.size() < 16) queue_.push_back(utf8ToUtf16(t));
    cv_.notify_one();
  }
  void stop() override {
    if (exe_.empty()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.clear();
    cancel_ = true;
    cv_.notify_one();
  }
  void shutdown() override {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      quit_ = true;
      cv_.notify_one();
    }
    if (worker_.joinable()) worker_.join();
  }

 private:
  void loop() {
    for (;;) {
      std::u16string text;
      bool cancel = false;
      {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return quit_ || cancel_ || !queue_.empty(); });
        if (quit_) return;
        cancel = cancel_;
        cancel_ = false;
        if (!queue_.empty()) {
          text = std::move(queue_.front());
          queue_.pop_front();
        }
      }
      if (cancel) run({u"spd-say", u"-C"}, 1000);
      if (!text.empty()) run({u"spd-say", u"-N", u"BlindCraft", u"--", text}, 0);
    }
  }
  void run(const std::vector<std::u16string>& argv, DWORD waitMs) {
    std::u16string cmd16 = buildCommandLine(argv);
    std::wstring cmd(cmd16.begin(), cmd16.end());
    std::wstring exe = widen(exe_);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                       nullptr, &si, &pi)) {
      if (waitMs) WaitForSingleObject(pi.hProcess, waitMs);
      CloseHandle(pi.hThread);
      CloseHandle(pi.hProcess);
    }
  }
  bool checked_ = false;
  std::string exe_;
  std::thread worker_;
  std::mutex mutex_;
  std::condition_variable cv_;
  std::deque<std::u16string> queue_;
  bool cancel_ = false, quit_ = false;
};

// ---------------------------------------------------------------- SAPI 5
// Defined here so no sapi.lib is needed (same values as sapi.h).
const CLSID kClsidSpVoice = {0x96749377, 0x3391, 0x11d2, {0x9e, 0xe3, 0x00, 0xc0, 0x4f, 0x79, 0x73, 0x96}};
const IID kIidSpVoice = {0x6c44df74, 0x72b9, 0x4992, {0xa1, 0xec, 0xef, 0x99, 0x6e, 0x04, 0x22, 0xd4}};

class SapiBackend : public SpeechBackend {
 public:
  const char* id() const override { return "sapi"; }
  const char* label() const override { return "SAPI"; }
  bool init() override {
    if (!tried_) {
      tried_ = true;
      HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
      comInit_ = SUCCEEDED(hr);
      if (FAILED(CoCreateInstance(kClsidSpVoice, nullptr, CLSCTX_ALL, kIidSpVoice,
                                  reinterpret_cast<void**>(&voice_))))
        voice_ = nullptr;
    }
    return voice_ != nullptr;
  }
  bool present() override { return voice_ != nullptr; }
  void speak(const std::string& t, bool interrupt) override {
    if (!voice_) return;
    DWORD flags = SPF_ASYNC | SPF_IS_NOT_XML;
    if (interrupt) flags |= SPF_PURGEBEFORESPEAK;
    voice_->Speak(widen(t).c_str(), flags, nullptr);
  }
  void stop() override {
    if (voice_) voice_->Speak(nullptr, SPF_PURGEBEFORESPEAK, nullptr);
  }
  void shutdown() override {
    if (voice_) voice_->Release();
    voice_ = nullptr;
    if (comInit_) CoUninitialize();
    comInit_ = false;
  }

 private:
  bool tried_ = false;
  bool comInit_ = false;
  ISpVoice* voice_ = nullptr;
};

}  // namespace

Speech::Speech() {
  backends_.push_back(std::make_unique<NvdaBackend>());
  backends_.push_back(std::make_unique<JawsBackend>());
  backends_.push_back(std::make_unique<TolkBackend>());
  backends_.push_back(std::make_unique<ZdsrBackend>());
  backends_.push_back(std::make_unique<BoyBackend>());
  backends_.push_back(std::make_unique<SpeechdBackend>());
  backends_.push_back(std::make_unique<SapiBackend>());
}

Speech::~Speech() { shutdown(); }

void Speech::start(const std::string& preferred) {
  SetConsoleOutputCP(CP_UTF8);
  current_ = nullptr;
  auto_ = preferred.empty() || preferred == "auto";
  if (preferred != "auto" && !preferred.empty()) {
    for (auto& b : backends_)
      if (preferred == b->id() && b->init()) current_ = b.get();
  }
  if (!current_) {
    for (auto& b : backends_)
      if (b->init() && b->present()) {
        current_ = b.get();
        break;
      }
  }
}

void Speech::shutdown() {
  for (auto& b : backends_) b->shutdown();
  current_ = nullptr;
}

void Speech::sayRaw(const std::string& text, bool interrupt) {
  // Echo to the console when no screen reader is speaking, so a terminal
  // (Wine) or a log still shows the text; with a screen reader the console
  // echo would be read twice while the console window has focus.
  const bool echo = echo_ == Echo::On ||
                    (echo_ == Echo::Auto && (!current_ || std::string(current_->id()) == "sapi"));
  if (echo) {
    std::fputs(text.c_str(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
  }
  if (current_) {
    current_->speak(text, interrupt);
    if (braille_) current_->braille(text);
  }
}

bool Speech::recheck() {
  // In auto mode, a screen reader started after BlindCraft takes over from
  // the SAPI fallback (checked at most every 3 seconds).
  if (!auto_ || (current_ && std::string(current_->id()) != "sapi")) return false;
  const DWORD now = GetTickCount();
  if (now - lastRecheck_ < 3000) return false;
  lastRecheck_ = now;
  for (auto& b : backends_) {
    if (std::string(b->id()) == "sapi") break;  // everything before SAPI is preferred
    if (b->init() && b->present()) {
      if (current_) current_->stop();
      current_ = b.get();
      return true;
    }
  }
  return false;
}

std::string Speech::diagnostics() {
  std::string out = "Speech: using " + currentLabel() + (auto_ ? " (auto)" : " (chosen in blindcraft.ini)") + "\n";
  for (auto& b : backends_) out += std::string("  ") + b->id() + ": " + b->status() + "\n";
  return out;
}

void Speech::say(const std::string& utf8, bool interrupt) {
  recheck();
  const std::string text = sanitizeForSpeech(utf8, 1000);
  if (text.empty()) return;
  history_.push_back(text);
  if (history_.size() > 100) history_.pop_front();
  historyPos_ = history_.size() - 1;
  sayRaw(text, interrupt);
}

void Speech::stop() {
  if (current_) current_->stop();
}

void Speech::repeatLast() {
  if (history_.empty()) return;
  historyPos_ = history_.size() - 1;
  sayRaw(history_.back(), true);
}

void Speech::previous() {
  if (history_.empty()) return;
  if (historyPos_ > 0) --historyPos_;
  sayRaw(history_[historyPos_], true);
}

std::string Speech::cycle() {
  size_t start = 0;
  for (size_t i = 0; i < backends_.size(); ++i)
    if (backends_[i].get() == current_) start = i + 1;
  for (size_t n = 0; n < backends_.size(); ++n) {
    SpeechBackend* b = backends_[(start + n) % backends_.size()].get();
    if (b->init() && b->present()) {
      if (current_ && current_ != b) current_->stop();
      current_ = b;
      return b->label();
    }
  }
  return currentLabel();
}

std::string Speech::currentId() const { return current_ ? current_->id() : "none"; }
std::string Speech::currentLabel() const { return current_ ? current_->label() : "none"; }

} // namespace bc
