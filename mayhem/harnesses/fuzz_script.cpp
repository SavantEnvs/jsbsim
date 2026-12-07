// Script XML: FGFDMExec::LoadScript (which loads the aircraft and initial
// conditions it names from the bundled data), then RunIC + up to 200 steps.
#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  fuzz::init();
  std::string path = fuzz::write_file("script.xml", data, size);
  try {
    JSBSim::FGFDMExec fdm;
    fuzz::setup(fdm);
    if (fdm.LoadScript(SGPath(path))) fuzz::run(fdm, 200);
  } catch (...) {
  }
  return 0;
}
