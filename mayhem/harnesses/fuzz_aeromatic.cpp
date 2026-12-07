// AeromatiC++ parameter file (what `aeromatic -i <file>` reads): one line per
// parameter, fed to Param::set in the same order as aeromatic.cpp's main(),
// then Aeromatic::fdm() generates the JSBSim XML files. The output directory
// parameter is replaced by the harness's scratch dir, '/' in the aircraft name
// (which names the generated files) becomes '_', and overwrite is forced on, so
// files never land elsewhere; everything else comes from the input. The
// scratch dir is emptied at the start of every input (fuzz_scratch.h), so no
// input sees files a previous one generated.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <unistd.h>

#include "Aircraft.h"
#include "Systems/Propulsion.h"
#include "Systems/Thruster.h"
#include "fuzz_scratch.h"

// Thruster::get_name() points into the thruster's own char array.
static void no_slash(char* name) {
  for (char* c = name; *c; ++c)
    if (*c == '/') *c = '_';
}

static void ask(std::istream& in, Aeromatic::Param* param) {
  std::string input;
  std::getline(in, input);
  if (!input.empty() && input[0] != ' ') {
    if (input == "?" || input == "h" || input == "help") std::getline(in, input);
    if (!input.empty() && input[0] != ' ') param->set(input);
  }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::string& tmp = fuzz_scratch::fresh("aeromatic-fuzz");
  std::istringstream in(std::string(reinterpret_cast<const char*>(data), size));
  Aeromatic::Aeromatic aeromatic;
  for (auto it : aeromatic._general_order) ask(in, aeromatic._general[it]);
  for (auto it : aeromatic._weight_balance_order) ask(in, aeromatic._weight_balance[it]);
  for (auto it : aeromatic._geometry_order) ask(in, aeromatic._geometry[it]);
  for (auto system : aeromatic.get_systems()) {
    Aeromatic::Param* param;
    system->param_reset();
    while ((param = system->param_next()) != 0) ask(in, param);
  }
  // Keep generated files in the scratch dir (the input may name any directory).
  strncpy(aeromatic._path, tmp.c_str(), Aeromatic::PARAM_MAX_STRING);
  aeromatic._path[Aeromatic::PARAM_MAX_STRING] = 0;
  aeromatic._subdir = false;
  // The aircraft, engine and thruster names are file name components
  // (_dir + "/" + _name + ".xml", Engines/<engine>.xml, Engines/<thruster>.xml):
  // no '/' so they cannot leave _dir. With overwrite on, fdm() never stops on
  // a file that already exists.
  no_slash(aeromatic._name);
  for (auto system : aeromatic.get_systems()) {
    auto* prop = dynamic_cast<Aeromatic::Propulsion*>(system);
    if (!prop) continue;
    no_slash(prop->_engine_name);
    for (auto engine : prop->_propulsion)
      if (engine->_thruster) no_slash(const_cast<char*>(engine->_thruster->get_name()));
  }
  aeromatic._overwrite = true;
  if (aeromatic.fdm()) aeromatic.write_fgfs();
  return 0;
}
