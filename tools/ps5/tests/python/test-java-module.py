#!/usr/bin/env python3
"""Check that only Java is opened through dlopen(), once, and from the folder JAVA_HOME names."""
# SPDX-License-Identifier: GPL-2.0-or-later

import ps5_test_paths
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = ps5_test_paths.ROOT
CC = shutil.which("clang-18") or shutil.which("clang")
HARNESS = r"""
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void* __dlopen(const char*, int);
void* __dlsym(void*, const char*);
int __dlclose(void*);
char* __dlerror(void);

static int loads, load_result = 7, start_result, missing;
static char loaded[512], folder[512], asked[64], logged[1024];
static void (*log_to)(const char*);
static int java_function;

static void configure(const char* app, void (*log)(const char*))
{
  strcpy(folder, app);
  log_to = log;
}
static void* symbol(const char* name)
{
  strcpy(asked, name);
  return strcmp(name, "nothing") ? &java_function : NULL;
}
int sceKernelLoadStartModule(const char* path, size_t size, const void* args, unsigned int flags,
                             const void* option, int* result)
{
  (void)size; (void)args; (void)flags; (void)option;
  ++loads;
  strcpy(loaded, path);
  *result = start_result;
  return load_result;
}
int sceKernelDlsym(int handle, const char* name, void** address)
{
  assert(handle == load_result);
  if (missing)
    return -1;
  *address = strcmp(name, "kodi_java_configure") ? (void*)symbol : (void*)configure;
  return 0;
}
int sceKernelDebugOutText(int channel, const char* text)
{
  (void)channel;
  strncat(logged, text, sizeof(logged) - strlen(logged) - 1);
  return 0;
}

int main(int argc, char** argv)
{
  char path[600], expected[600];
  assert(argc == 3);
  /* Anything else still fails, and says so. */
  assert(__dlopen("libaacs.so", 0) == NULL);
  assert(strstr(__dlerror(), "not available"));
  assert(__dlerror() == NULL);
  assert(__dlopen(NULL, 0) == NULL);
  unsetenv("JAVA_HOME");
  assert(__dlopen("/usr/lib/jvm/lib/server/libjvm.so", 0) == NULL);
  assert(loads == 0);

  snprintf(path, sizeof(path), "%s/assets/java17", argv[1]);
  setenv("JAVA_HOME", path, 1);
  strcat(path, "/lib/server/libjvm.so");
  if (!strcmp(argv[2], "refused"))
  {
    load_result = -5;
    assert(__dlopen(path, 0) == NULL && loads == 1);
    assert(strstr(logged, "0xfffffffb"));
    /* A disc tries several folders; one refusal is enough. */
    assert(__dlopen(path, 0) == NULL && loads == 1);
    return 0;
  }
  if (!strcmp(argv[2], "incomplete"))
  {
    missing = 1;
    assert(__dlopen(path, 0) == NULL && loads == 1);
    return 0;
  }
  void* java = __dlopen(path, 0);
  assert(java && loads == 1);
  snprintf(expected, sizeof(expected), "%s/assets/java17/libkodi-java.sprx", argv[1]);
  assert(!strcmp(loaded, expected));
  assert(!strcmp(folder, argv[1]));
  assert(__dlsym(java, "JNI_CreateJavaVM") == &java_function);
  assert(!strcmp(asked, "JNI_CreateJavaVM"));
  assert(__dlsym(java, "nothing") == NULL && __dlerror());
  assert(__dlsym(NULL, "JNI_CreateJavaVM") == NULL);
  log_to("Java says hello");
  assert(strstr(logged, "Java says hello\n"));
  /* Java cannot be started twice in one process, so it stays loaded between discs. */
  assert(__dlclose(java) == 0);
  assert(__dlopen(path, 0) == java && loads == 1);
  return 0;
}
"""


@unittest.skipUnless(CC, "clang required")
class JavaModuleTest(unittest.TestCase):
    def check(self, case):
        with tempfile.TemporaryDirectory(prefix="ps5-java-module-") as directory:
            directory = Path(directory)
            java = directory / "title/assets/java17"
            java.mkdir(parents=True)
            module = java / "libkodi-java.sprx"
            module.write_bytes(b"module")
            module.chmod(0o644)
            source, program = directory / "harness.c", directory / "harness"
            source.write_text(HARNESS)
            subprocess.run([CC, "-Wall", "-Wextra", "-Werror", "-Wno-pedantic", "-o", str(program),
                            str(source), str(ROOT / "shims/native-app/java_module.c")], check=True)
            subprocess.run([str(program), str(directory / "title"), case], check=True)
            # The console only loads modules that are marked executable.
            self.assertEqual(module.stat().st_mode & 0o111, 0o111)

    def test_java_is_loaded_once_and_told_where_the_title_is(self):
        self.check("works")

    def test_a_refused_module_is_not_tried_again(self):
        self.check("refused")

    def test_a_module_without_the_entry_points_is_not_used(self):
        self.check("incomplete")


if __name__ == "__main__":
    unittest.main()
