// Engine definition XML: the bundled 737 model loads its engine file "CFM56"
// from the engine directory, which here is the scratch dir holding the input as
// CFM56.xml next to a copy of the bundled "direct" thruster. Reaches FGEngine and
// FGTurbine/FGPiston/FGRocket/FGTurboProp/FGElectric/FGBrushLessDCMotor loaders.
#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  fuzz::init();
  fuzz::copy_file(fuzz::g_root + "/engine/direct.xml", fuzz::g_tmp + "/direct.xml");
  fuzz::write_file("CFM56.xml", data, size);
  try {
    JSBSim::FGFDMExec fdm;
    fuzz::setup(fdm);
    if (fdm.LoadModel(SGPath(fuzz::g_root + "/aircraft/737"), SGPath(fuzz::g_tmp),
                      SGPath(fuzz::g_root + "/systems"), "737", false)) {
      fdm.SetPropertyValue("fcs/throttle-cmd-norm[0]", 1.0);
      fdm.SetPropertyValue("propulsion/set-running", -1);
      fuzz::run(fdm, 20);
    }
  } catch (...) {
  }
  return 0;
}
