// Known-answer functional tests for the three parsers the fuzz targets cover. Built with
// normal (non-sanitizer) flags by build.sh and run by test.sh. Each check prints
// "PASS <name>" or "FAIL <name>: <detail>"; test.sh counts them.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <QtCore/QBuffer>
#include <QtCore/QByteArray>
#include <QtCore/QProcessEnvironment>
#include <QtCore/QString>
#include <QtCore/QTemporaryDir>

#include <webots/utils/motion.h>
#include "WbIniParser.hpp"
#include "WbWaveFile.hpp"

static int failures = 0;
static void check(const char *name, bool ok, const std::string &detail = "") {
  if (ok)
    printf("PASS %s\n", name);
  else {
    printf("FAIL %s: %s\n", name, detail.c_str());
    failures++;
  }
}

static QString writeFile(const QTemporaryDir &dir, const char *name, const QByteArray &content) {
  const QString path = dir.filePath(name);
  FILE *f = fopen(path.toLocal8Bit().constData(), "wb");
  fwrite(content.constData(), 1, content.size(), f);
  fclose(f);
  return path;
}

static void appendU32(QByteArray &b, quint32 v) {
  for (int i = 0; i < 4; i++)
    b.append(char((v >> (8 * i)) & 0xff));
}
static void appendU16(QByteArray &b, quint16 v) {
  b.append(char(v & 0xff));
  b.append(char(v >> 8));
}

static QByteArray makeWav(quint16 channels, quint32 rate, const QVector<qint16> &samples) {
  QByteArray b;
  b.append("RIFF");
  appendU32(b, 36 + samples.size() * 2);
  b.append("WAVE");
  b.append("fmt ");
  appendU32(b, 16);
  appendU16(b, 1);
  appendU16(b, channels);
  appendU32(b, rate);
  appendU32(b, rate * channels * 2);
  appendU16(b, channels * 2);
  appendU16(b, 16);
  b.append("data");
  appendU32(b, samples.size() * 2);
  for (qint16 s : samples)
    appendU16(b, quint16(s));
  return b;
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s <webots source root>\n", argv[0]);
    return 2;
  }
  const std::string root = argv[1];
  QTemporaryDir dir;

  // --- motion files (libController) ---
  {
    WbMotionRef m = wbu_motion_new((root + "/projects/robots/softbank/nao/motions/HandWave.motion").c_str());
    check("motion_handwave_loads", m != NULL);
    if (m) {
      check("motion_handwave_duration", wbu_motion_get_duration(m) == 5000,
            std::to_string(wbu_motion_get_duration(m)));
      wbu_motion_set_time(m, 1234);
      check("motion_set_time", wbu_motion_get_time(m) == 1234, std::to_string(wbu_motion_get_time(m)));
      check("motion_not_over", !wbu_motion_is_over(m));
      wbu_motion_delete(m);
    } else {
      check("motion_handwave_duration", false, "not loaded");
      check("motion_set_time", false, "not loaded");
      check("motion_not_over", false, "not loaded");
    }
    const QString p = writeFile(dir, "small.motion",
                                "#WEBOTS_MOTION,V1.0,A,B\n00:00:000,P1,0.1,0.2\n00:01:250,P2,0.3,*\n");
    m = wbu_motion_new(p.toLocal8Bit().constData());
    check("motion_small_duration", m && wbu_motion_get_duration(m) == 1250,
          m ? std::to_string(wbu_motion_get_duration(m)) : "not loaded");
    if (m)
      wbu_motion_delete(m);
    const QString bad = writeFile(dir, "bad.motion", "#NOT_A_MOTION,V1.0,A\n00:00:000,P1,0\n");
    check("motion_bad_header_rejected", wbu_motion_new(bad.toLocal8Bit().constData()) == NULL);
    const QString bad2 = writeFile(dir, "bad2.motion", "#WEBOTS_MOTION,V1.0,A,B\n00:00:000,P1,0.1\n");
    check("motion_missing_value_rejected", wbu_motion_new(bad2.toLocal8Bit().constData()) == NULL);
  }

  // --- runtime.ini (simulator WbIniParser) ---
  {
    WbIniParser p(QString::fromStdString(root + "/tests/api/controllers/runtime_config_file/runtime.ini"));
    check("ini_valid", p.isValid());
    check("ini_size", p.size() == 8, std::to_string(p.size()));
    if (p.size() == 8) {
      check("ini_section_lowercased", p.sectionAt(0) == "environment variables with paths",
            p.sectionAt(0).toStdString());
      check("ini_key", p.keyAt(1) == "TEST", p.keyAt(1).toStdString());
      check("ini_comment_stripped", p.valueAt(1) == "test1/test2:test3", p.valueAt(1).toStdString());
      check("ini_quoted_value", p.valueAt(3) == "$(TEST_RELATIVE_PATHS);C:\\Program Files;My Documents\\Images",
            p.valueAt(3).toStdString());
      QProcessEnvironment env;
      env.insert("WEBOTS_HOME", "/opt/webots");
      env.insert("TEST_RELATIVE_PATHS", "a/b");
      check("ini_resolved", p.resolvedValueAt(2, env) == "/opt/webots", p.resolvedValueAt(2, env).toStdString());
      check("ini_resolved_linux", p.resolvedValueAt(5, env) == "a/b:test3", p.resolvedValueAt(5, env).toStdString());
    } else {
      for (const char *n : {"ini_section_lowercased", "ini_key", "ini_comment_stripped", "ini_quoted_value",
                            "ini_resolved", "ini_resolved_linux"})
        check(n, false, "wrong size");
    }
    WbIniParser bad(writeFile(dir, "bad.ini", "[s]\nKEY;x=1\n"));
    check("ini_illegal_key_invalid", !bad.isValid());
  }

  // --- WAV (simulator WbWaveFile) ---
  {
    QBuffer dev;
    dev.setData(makeWav(2, 22050, {100, -200, 300, -400}));
    dev.open(QIODevice::ReadOnly);
    WbWaveFile w("t.wav", &dev);
    bool threw = false;
    try {
      w.loadFromFile("wav");
    } catch (const QString &) {
      threw = true;
    }
    check("wav_stereo_loads", !threw);
    check("wav_stereo_header", w.nChannels() == 2 && w.rate() == 22050 && w.bitsPerSample() == 16 && w.bufferSize() == 4);
    check("wav_samples", w.bufferSize() == 4 && w.buffer()[1] == -200 && w.buffer()[2] == 300);
    w.convertToMono(0);
    check("wav_mono", w.nChannels() == 1 && w.bufferSize() == 2 && w.buffer()[0] == -50 && w.buffer()[1] == -50,
          std::to_string(w.bufferSize()));

    QBuffer dev2;
    dev2.setData(makeWav(2, 8000, {1, 2, 3, 4}));
    dev2.open(QIODevice::ReadOnly);
    WbWaveFile w2("t2.wav", &dev2);
    try {
      w2.loadFromFile("wav", 1);
    } catch (const QString &) {
    }
    check("wav_left_channel", w2.nChannels() == 1 && w2.bufferSize() == 2 && w2.buffer()[0] == 1 && w2.buffer()[1] == 3);

    QBuffer dev3;
    dev3.setData(QByteArray("RIFF\x10\0\0\0WAVX", 12));
    dev3.open(QIODevice::ReadOnly);
    WbWaveFile w3("t3.wav", &dev3);
    QString err;
    try {
      w3.loadFromFile("wav");
    } catch (const QString &e) {
      err = e;
    }
    check("wav_bad_type_rejected", err.contains("Wrong WAVE type"), err.toStdString());
  }

  printf("DONE failures=%d\n", failures);
  return failures ? 1 : 0;
}
