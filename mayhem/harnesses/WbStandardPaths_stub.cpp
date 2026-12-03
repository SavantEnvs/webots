// Link-only stand-in for the two WbStandardPaths functions WbWaveFile.cpp references.
// They are used only on WbWaveFile's non-WAV path (which shells out to ffmpeg/avconv);
// the harness and the self-test always pass "wav", so these are never called. The real
// WbStandardPaths.cpp pulls in WbPreferences/WbSimulationState/WbSysInfo/WbApplicationInfo
// and with them most of the simulator.
#include <cstdlib>

#include "WbStandardPaths.hpp"

const QString &WbStandardPaths::webotsHomePath() {
  abort();
}
const QString &WbStandardPaths::webotsTmpPath() {
  abort();
}
