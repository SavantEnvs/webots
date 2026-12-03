// Fuzzes the simulator's WAV reader (src/webots/sound/WbWaveFile.cpp) the way
// WbSoundEngine loads a sound: WbWaveFile(name, device) + loadFromFile("wav", side), then
// convertToMono(). Both the full-stereo (side 0) and single-channel (side 1) paths run.
// loadFromFile() reports invalid files by throwing a QString, which the caller catches.
#include <cstdint>

#include <QtCore/QBuffer>
#include <QtCore/QByteArray>
#include <QtCore/QString>

#include "WbWaveFile.hpp"

static void loadOnce(const QByteArray &bytes, int side) {
  QBuffer device;
  device.setData(bytes);
  if (!device.open(QIODevice::ReadOnly))
    return;
  WbWaveFile wave(QStringLiteral("fuzz.wav"), &device);
  try {
    wave.loadFromFile(QStringLiteral("wav"), side);
    wave.convertToMono(0.0);
    (void)wave.buffer();
    (void)wave.bufferSize();
    (void)wave.rate();
  } catch (const QString &) {
  }
  device.close();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const QByteArray bytes(reinterpret_cast<const char *>(data), static_cast<qsizetype>(size));
  loadOnce(bytes, 0);
  loadOnce(bytes, 1);
  return 0;
}
