/**
 * File: lash-job-list.cc
 * ----------------------
 * Presents the implementation of the LASHJobList mutation methods.
 */

#include "lash-job-list.h"
#include "lash-exception.h"
#include <iostream>
#include <iomanip>
#include <sstream>
using namespace std;

LASHJob LASHJobList::njob; // njob stands for no-job

LASHJob& LASHJobList::addJob(const LASHJobState& state) {
  jobs[next] = LASHJob(next, state);
  return jobs[next++];
}

bool LASHJobList::hasForegroundJob() const {
  const LASHJob& job = getForegroundJob();
  return &job != &njob;
}

LASHJob& LASHJobList::getForegroundJob() {
  for (pair<const size_t, LASHJob>& p: jobs) {
    LASHJob& job = p.second;
    if (job.getState() == kForeground) {
      return job;
    }
  }

  return njob;
}

const LASHJob& LASHJobList::getForegroundJob() const {
  return const_cast<LASHJobList *>(this)->getForegroundJob();
}

bool LASHJobList::containsJob(size_t num) const {
  return jobs.find(num) != jobs.cend();
}

LASHJob& LASHJobList::getJob(size_t num) {
  if (!containsJob(num)) return njob;
  return jobs[num];
}

const LASHJob& LASHJobList::getJob(size_t num) const {
  return const_cast<LASHJobList *>(this)->getJob(num);
}

bool LASHJobList::containsProcess(pid_t pid) const {
  const LASHJob& job = getJobWithProcess(pid);
  return &job != &njob;
}

LASHJob& LASHJobList::getJobWithProcess(pid_t pid) {
  for (pair<const size_t, LASHJob>& p: jobs) {
    LASHJob& job = p.second;
    if (job.containsProcess(pid)) {
      return job;
    }
  }

  return njob;
}

const LASHJob& LASHJobList::getJobWithProcess(pid_t pid) const {
  return const_cast<LASHJobList *>(this)->getJobWithProcess(pid);
}

void LASHJobList::synchronize(LASHJob& job) {
  const vector<LASHProcess>& processes = job.getProcesses();
  bool somethingIsRunning = false;
  for (const LASHProcess& process: processes) {
    if (process.getState() == kRunning) {
      somethingIsRunning = true;
      break;
    }
  }

  if (!somethingIsRunning) {
    job.setState(kBackground); // make sure it's not categorized as foreground
  }

  for (const LASHProcess& process: processes) {
    if (process.getState() != kTerminated) {
      return;
    }
  }

  jobs.erase(job.getNum());
}

ostream& operator<<(ostream& os, const LASHJobList& joblist) {
  for (const pair<size_t, LASHJob>& p: joblist.jobs)
    os << p.second << endl;
  return os;
}
