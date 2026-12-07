// Per-process scratch directory shared by every harness: created once under
// $TMPDIR, emptied at the start of every input so nothing a previous input
// wrote (generated files, output logs, state files) is visible to the next.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ftw.h>
#include <string>

namespace fuzz_scratch {

static std::string g_dir;

static int remove_entry(const char* path, const struct stat*, int, struct FTW* ftw) {
  if (ftw->level > 0) remove(path);  // keep the scratch dir itself
  return 0;
}

// Returns the scratch dir, empty.
static const std::string& fresh(const char* prefix) {
  if (g_dir.empty()) {
    const char* t = getenv("TMPDIR");
    std::string tmpl = std::string(t && *t ? t : "/tmp") + "/" + prefix + "-XXXXXX";
    char* p = strdup(tmpl.c_str());
    if (!mkdtemp(p)) abort();
    g_dir = p;
    free(p);
  } else {
    nftw(g_dir.c_str(), remove_entry, 16, FTW_DEPTH | FTW_PHYS);
  }
  return g_dir;
}

}  // namespace fuzz_scratch
