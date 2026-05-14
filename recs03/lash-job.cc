/**
 * File: lash-job.cc
 * -----------------
 * Provides the implementations of the LASHJob method set.
 */

#include "lash-job.h"
#include <iomanip> // for setw
#include <sstream> // for ostringstream
using namespace std;

LASHProcess LASHJob::nprocess;

bool LASHJob::containsProcess(pid_t pid) const {
  const LASHProcess& process = getProcess(pid);
  return &process != &nprocess;
}

LASHProcess& LASHJob::getProcess(pid_t pid) {
  for (LASHProcess& process: processes) {
    if (process.getID() == pid) {
      return process;
    }
  }

  return nprocess;
}

const LASHProcess& LASHJob::getProcess(pid_t pid) const {
  return const_cast<LASHJob *>(this)->getProcess(pid);
}

ostream& operator<<(ostream& os, const LASHJob& job) {
  ostringstream oss;
  oss << "[" << job.num << "]";
  os << setw(oss.str().size()) << oss.str() << " ";
  if (job.processes.empty()) return os << "(job is empty, devoid of processes)";
  os << job.processes[0];
  for (size_t i = 1; i < job.processes.size(); i++) {
    os << " |" << endl;
    os << setw(oss.str().size()) << " " << " " << job.processes[i];
  }

  return os;
}
