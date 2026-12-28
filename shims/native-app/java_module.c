/*
 *  dlopen() for the one library a disc may ask for: Java.
 *
 *  A native title has no runtime loader, but the console can load signed
 *  modules. libbluray opens $JAVA_HOME/.../libjvm.so when a disc's menu is a
 *  Java program. Java for this title is a module in that same folder,
 *  libkodi-java.sprx, which is optional: without it, every open fails cleanly,
 *  as it does for any other library.
 *
 *  The module stays loaded until Kodi exits. Java cannot be started twice in
 *  one process, and libbluray finds the running one for the next disc.
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define JAVA_FOLDER "/assets/java17"
#define JAVA_MODULE "/libkodi-java.sprx"

int sceKernelLoadStartModule(const char* path, size_t size, const void* args, unsigned int flags,
                             const void* option, int* result);
int sceKernelDlsym(int handle, const char* name, void** address);
int sceKernelDebugOutText(int channel, const char* text);

/* The modules' own interface, see kodi_java.cpp in ps5-java25-homebrew. */
typedef void (*java_configure)(const char* title, void (*log)(const char*));
typedef void* (*java_symbol)(const char* name);

static pthread_mutex_t g_java_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_java_tried;
static java_symbol g_java_symbol;
static const char* g_dl_error;

/* Kodi may put these lines in its own log too. */
__attribute__((weak)) void ps5_java_log(const char* text)
{
  (void)text;
}

static void java_log(const char* text)
{
  char line[1024];
  snprintf(line, sizeof(line), "[kodi-ps5] java: %s\n", text);
  sceKernelDebugOutText(0, line);
  ps5_java_log(text);
}

static java_symbol load_java(const char* home)
{
  char path[512];
  char title[512];
  char message[640];
  struct stat st;
  const size_t length = strlen(home);
  const size_t folder = strlen(JAVA_FOLDER);

  if (length <= folder || length + sizeof(JAVA_MODULE) > sizeof(path) ||
      strcmp(home + length - folder, JAVA_FOLDER) != 0)
  {
    java_log("JAVA_HOME is not this title's Java folder");
    return NULL;
  }
  memcpy(title, home, length - folder);
  title[length - folder] = '\0';
  strcpy(path, home);
  strcat(path, JAVA_MODULE);
  if (stat(path, &st) != 0)
  {
    java_log("this title has no Java module");
    return NULL;
  }
  if ((st.st_mode & 0111) != 0111)
    chmod(path, (st.st_mode & 0777) | 0111);

  int start = 0;
  const int handle = sceKernelLoadStartModule(path, 0, NULL, 0, NULL, &start);
  if (handle < 0 || start != 0)
  {
    snprintf(message, sizeof(message), "cannot load %s: handle=0x%x start=0x%x", path,
             (unsigned int)handle, (unsigned int)start);
    java_log(message);
    return NULL;
  }
  void* configure = NULL;
  void* symbol = NULL;
  if (sceKernelDlsym(handle, "kodi_java_configure", &configure) != 0 || !configure ||
      sceKernelDlsym(handle, "kodi_java_symbol", &symbol) != 0 || !symbol)
  {
    java_log("the Java module lacks its entry points");
    return NULL;
  }
  ((java_configure)configure)(title, java_log);
  java_log("module loaded");
  return (java_symbol)symbol;
}

void* __dlopen(const char* filename, int flags)
{
  (void)flags;
  const char* name = filename ? strrchr(filename, '/') : NULL;
  const char* home = getenv("JAVA_HOME");
  if (!name || strcmp(name, "/libjvm.so") != 0 || !home)
  {
    g_dl_error = "dynamic loading is not available in this PS5 title";
    return NULL;
  }
  pthread_mutex_lock(&g_java_lock);
  if (!g_java_tried)
  {
    g_java_tried = 1;
    g_java_symbol = load_java(home);
  }
  void* handle = g_java_symbol ? (void*)&g_java_symbol : NULL;
  pthread_mutex_unlock(&g_java_lock);
  if (!handle)
    g_dl_error = "Java could not be loaded";
  return handle;
}

void* __dlsym(void* handle, const char* symbol)
{
  void* address =
      handle && handle == (void*)&g_java_symbol && symbol ? g_java_symbol(symbol) : NULL;
  if (!address)
    g_dl_error = "no such symbol";
  return address;
}

int __dlclose(void* handle)
{
  return handle && handle == (void*)&g_java_symbol ? 0 : -1;
}

int __dladdr(void* addr, void* info)
{
  (void)addr;
  (void)info;
  return 0;
}

char* __dlerror(void)
{
  const char* error = g_dl_error;
  g_dl_error = NULL;
  return (char*)error;
}
