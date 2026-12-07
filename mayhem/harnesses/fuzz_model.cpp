// Aircraft model XML: FGFDMExec::LoadModel on the input as <scratch>/fuzz.xml,
// then RunIC + a few steps. Reaches the XML parser and every model's Load()
// (FCS components, functions, tables, aerodynamics, mass balance, ground
// reactions, propulsion, buoyancy, external reactions).
#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  fuzz::init();
  fuzz::write_file("fuzz.xml", data, size);
  try {
    JSBSim::FGFDMExec fdm;
    fuzz::setup(fdm);
    if (fdm.LoadModel(SGPath(fuzz::g_tmp), SGPath(fuzz::g_root + "/engine"),
                      SGPath(fuzz::g_root + "/systems"), "fuzz", false))
      fuzz::run(fdm, 20);
  } catch (...) {
  }
  return 0;
}
