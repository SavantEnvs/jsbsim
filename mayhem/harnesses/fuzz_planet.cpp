// Planet XML: FGFDMExec::LoadPlanet on the input (FGInertial::Load, planet
// constants, atmosphere model selection), then the bundled "ball" model is
// loaded against that planet and run a few steps.
#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  fuzz::init();
  std::string path = fuzz::write_file("planet.xml", data, size);
  try {
    JSBSim::FGFDMExec fdm;
    fuzz::setup(fdm);
    if (fdm.LoadPlanet(SGPath(path), false) && fdm.LoadModel("ball"))
      fuzz::run(fdm, 20);
  } catch (...) {
  }
  return 0;
}
