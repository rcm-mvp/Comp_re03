/**
 * File: lash-parse-exception.h
 * ----------------------------
 * Defines and inline-implements a custom lash-parser exception
 * that gets thrown if there are any problems parsing a string
 * intended to be a lash pipeline.
 */

#ifndef _lash_parse_exception_
#define _lash_parse_exception_

#include "../lash-exception.h"
#include <string>

class LASHParseException: public LASHException {
 public:
   LASHParseException() : LASHException("General problem parsing string") {}
   LASHParseException(const std::string& message) : LASHException(message) {}
};

#endif
