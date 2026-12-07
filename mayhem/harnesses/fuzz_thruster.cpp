// Thruster definition XML: the bundled c182 model loads its thruster file
// "prop_81in2v" from the engine directory, which here is the scratch dir holding
// the input as prop_81in2v.xml next to a copy of the bundled engIO540AB1A5 engine.
// Reaches FGPropeller (tables), FGNozzle, FGRotor, FGThruster.
#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  fuzz::init();
  fuzz::copy_file(fuzz::g_root + "/engine/engIO540AB1A5.xml",
                  fuzz::g_tmp + "/engIO540AB1A5.xml");
  fuzz::write_file("prop_81in2v.xml", data, size);
  try {
    JSBSim::FGFDMExec fdm;
    fuzz::setup(fdm);
    if (fdm.LoadModel(SGPath(fuzz::g_root + "/aircraft/c182"), SGPath(fuzz::g_tmp),
                      SGPath(fuzz::g_root + "/systems"), "c182", false)) {
      fdm.SetPropertyValue("fcs/throttle-cmd-norm[0]", 1.0);
      fdm.SetPropertyValue("fcs/mixture-cmd-norm[0]", 1.0);
      fdm.SetPropertyValue("propulsion/set-running", -1);
      fuzz::run(fdm, 20);
    }
  } catch (...) {
  }
  return 0;
}
