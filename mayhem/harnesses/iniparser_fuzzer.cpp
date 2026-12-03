// Fuzzes the simulator's runtime.ini parser (src/webots/core/WbIniParser.cpp): the
// constructor parses the file, then every entry's value is resolved against a fixed
// environment, as WbController does for a controller's runtime.ini.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>

#include <QtCore/QProcessEnvironment>
#include <QtCore/QString>

#include "WbIniParser.hpp"

static const QProcessEnvironment &fixedEnvironment() {
  // Read-only after construction: the same for every input.
  static const QProcessEnvironment env = [] {
    QProcessEnvironment e;
    e.insert("WEBOTS_HOME", "/usr/local/webots");
    e.insert("HOME", "/home/user");
    e.insert("PATH", "/usr/bin:/bin");
    e.insert("TEST_RELATIVE_PATHS", "test1/test2:test3");
    return e;
  }();
  return env;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const char *tmpdir = getenv("TMPDIR");
  char path[4096];
  snprintf(path, sizeof(path), "%s/iniparser_fuzzer-XXXXXX", (tmpdir && tmpdir[0]) ? tmpdir : "/tmp");
  int fd = mkstemp(path);
  if (fd < 0)
    return 0;
  if (size && write(fd, data, size) != (ssize_t)size) {
    close(fd);
    unlink(path);
    return 0;
  }
  close(fd);

  {
    WbIniParser parser(QString::fromLocal8Bit(path));
    if (parser.isValid()) {
      for (int i = 0; i < parser.size(); ++i) {
        (void)parser.sectionAt(i);
        (void)parser.keyAt(i);
        QString v = parser.resolvedValueAt(i, fixedEnvironment());
        (void)v;
      }
    }
  }
  unlink(path);
  return 0;
}
