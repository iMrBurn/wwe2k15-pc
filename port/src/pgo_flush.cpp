// Built only for the instrumented PGO exes (build.ps1 -Pgo generate, see CMakeLists.txt). The
// profile runtime writes its counters at a normal process exit, which a test run that is killed (or
// an exit through TerminateProcess) never reaches, so a thread rewrites the file every 20 seconds.
// The file name has no merge pattern: each write replaces the previous one of the same process.

#include <chrono>
#include <thread>

extern "C" void __llvm_profile_set_filename(const char* name);
extern "C" int __llvm_profile_write_file(void);

namespace {
struct ProfileFlush {
  ProfileFlush() {
    __llvm_profile_set_filename("pgo-%p.profraw");
    std::thread([] {
      for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(20));
        __llvm_profile_write_file();
      }
    }).detach();
  }
} g_profile_flush;
}  // namespace
