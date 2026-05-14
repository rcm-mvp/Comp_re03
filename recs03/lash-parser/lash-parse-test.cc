/**
 * File: lash-parse-test.cc
 * ------------------------
 * Provides a test framework to exercise the pipeline class
 * exported by lash-parse.[h/cc].
 */

#include <iostream>

#include "lash-parse.h"
#include "lash-parse-exception.h"
#include "lash-readline.h"
using namespace std;

int main(int argc, char *argv[]) {
  rlinit(argc, argv);
  while (true) {
    string line;
    readline(line);
    if (line == "q") break;
    if (line.empty()) continue;
    try {
      pipeline p(line);
      cout << p;
    } catch (LASHParseException& e) {
      cerr << e.what() << endl;
    }
  }
  
  return 0;
}
