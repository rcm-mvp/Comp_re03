/**
 * File: lash-parse-utils.cc
 * -------------------------
 * Provides the implementation of parseNumber.
 */

#include "lash-parse-utils.h"
#include "lash-exception.h"
#include <cstdlib>
using namespace std;

size_t parseNumber(const char *arg, const string& usage) {
  if (arg == NULL) throw LASHException(usage);
  char *end;
  long num = strtol(arg, &end, 10);
  if (*end != '\0' || num < 0) throw LASHException(usage);
  return num;
}
