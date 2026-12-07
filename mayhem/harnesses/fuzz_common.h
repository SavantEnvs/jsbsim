// Shared helpers for the JSBSim fuzz harnesses (mayhem/harnesses/*.cpp).
//
// State kept across inputs, on purpose:
//  * one private scratch directory under $TMPDIR (created once, emptied at the
//    start of every input by init()), so the result depends only on the input;
//  * the data root (aircraft/, engine/, systems/ of the checkout), read-only.
// Every FGFDMExec is created and destroyed per input, so the property tree,
// models and outputs never leak between inputs.
//
// Nothing an input names is written outside the scratch dir: before RunIC,
// run() renames every <output> directive to <scratch>/outN and the aircraft
// (whose name picks the simulation/do_linearization file) to <scratch>/fuzz.
// Sockets are mocked out below, so <output type="SOCKET"/"FLIGHTGEAR"> and
// <input> directives never resolve a host, connect or bind a port.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <unistd.h>
#include <limits.h>
#include <netdb.h>
#include <sys/socket.h>
#include <cerrno>

#include "FGFDMExec.h"
#include "simgear/misc/sg_path.hxx"
#include "models/FGAircraft.h"
#include "fuzz_scratch.h"

// Environment mock: no network for the fuzzed process (FGfdmSocket is the
// only caller). A host lookup fails and no socket can be created.
extern "C" int getaddrinfo(const char*, const char*, const struct addrinfo*,
                           struct addrinfo** res) {
  if (res) *res = nullptr;
  return EAI_FAIL;
}
extern "C" int socket(int, int, int) {
  errno = EACCES;
  return -1;
}

namespace fuzz {

static std::string g_tmp;   // scratch dir for this process
static std::string g_root;  // JSBSim data root (the checkout)

// The data root is the directory holding the harness binary (build.sh installs
// the binaries at the checkout root), overridable with JSBSIM_FUZZ_ROOT.
static void init() {
  if (!g_tmp.empty()) {
    fuzz_scratch::fresh("jsbsim-fuzz");
    return;
  }
  // JSBSim prints a banner and verbose load logs unless JSBSIM_DEBUG=0; the
  // FGFDMExec constructor reads it.
  setenv("JSBSIM_DEBUG", "0", 1);
  const char* r = getenv("JSBSIM_FUZZ_ROOT");
  if (r && *r) {
    g_root = r;
  } else {
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) abort();
    buf[n] = 0;
    g_root = buf;
    g_root = g_root.substr(0, g_root.rfind('/'));
  }
  g_tmp = fuzz_scratch::fresh("jsbsim-fuzz");
}

static std::string write_file(const std::string& name, const uint8_t* data, size_t size) {
  std::string path = g_tmp + "/" + name;
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  f.write(reinterpret_cast<const char*>(data), size);
  return path;
}

static void copy_file(const std::string& from, const std::string& to) {
  std::ifstream in(from, std::ios::binary);
  if (!in) abort();  // the bundled data must be present
  std::ofstream out(to, std::ios::binary | std::ios::trunc);
  out << in.rdbuf();
}

// A fresh FGFDMExec with all paths set; output files go to the scratch dir.
static void setup(JSBSim::FGFDMExec& fdm) {
  fdm.SetRootDir(SGPath(g_root));
  fdm.SetAircraftPath(SGPath("aircraft"));
  fdm.SetEnginePath(SGPath("engine"));
  fdm.SetSystemsPath(SGPath("systems"));
  fdm.SetOutputPath(SGPath(g_tmp));
}

// RunIC and a bounded number of steps (a script's end time is input-controlled).
// Output files are opened by RunIC even when output is disabled, so every
// output directive is pinned to the scratch dir first.
// Child FDMs (<child> in a model) are pinned the same way.
static void pin(JSBSim::FGFDMExec& fdm, const std::string& id) {
  for (int i = 0; fdm.SetOutputFileName(i, g_tmp + "/out" + id + "_" + std::to_string(i)); ++i) {
  }
  fdm.GetAircraft()->SetAircraftName(g_tmp + "/fuzz" + id);
  fdm.DisableOutput();
  for (size_t c = 0; c < fdm.GetFDMCount(); ++c)
    pin(*fdm.GetChildFDM(c)->exec, id + "_" + std::to_string(c));
}

static void run(JSBSim::FGFDMExec& fdm, int steps) {
  pin(fdm, "");
  if (!fdm.RunIC()) return;
  for (int i = 0; i < steps; ++i)
    if (!fdm.Run()) break;
}

}  // namespace fuzz
