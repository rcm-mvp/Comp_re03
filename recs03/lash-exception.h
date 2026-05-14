/**
 * File: lash-exception.h
 * ----------------------
 * Defines and inline-implements a custom exception
 * that gets thrown if there are any problems encountered while lash
 * is running.
 *
 * Operative idiom with any function or method capable of throwing
 * a LASHException:
 *
 *     try {
 *        function();
 *        obj.method();
 *     } catch (const LASHException& e) {
 *        cerr << e.message() << endl;
 *     }
 */

#pragma once
#include <string>

class LASHException: public std::exception {

 public:
  LASHException(const std::string& message) : message(message) {}
  const char *what() const throw () { return message.c_str(); }

 private:
  std::string message;
};
