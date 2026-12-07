// Initial-conditions XML: FGInitialCondition::Load on the input (v1 and v2
// formats) for the bundled "ball" model, then RunIC + a few steps.
#include "fuzz_common.h"
#include "initialization/FGInitialCondition.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  fuzz::init();
  std::string path = fuzz::write_file("reset.xml", data, size);
  try {
    JSBSim::FGFDMExec fdm;
    fuzz::setup(fdm);
    if (!fdm.LoadModel("ball")) abort();  // bundled model must load
    if (fdm.GetIC()->Load(SGPath(path), false)) fuzz::run(fdm, 20);
  } catch (...) {
  }
  return 0;
}
