/**
 * File: lash-job.h
 * ----------------
 * LASHJob manages all of the bookkeeping details associated
 * with a lash job.  The following code snippet illustrates
 * how an individual LASHJob is manipulated.
 *
 *     static LASHJob createJob(size_t num, const vector<LASHProcess>& processes) {
 *       LASHJob job(num, kBackground);
 *       for (const LASHProcess& process: processes) job.addProcess(process);
 *     }
 *
 * In practice, LASHJobs are constructed by the JobList, which
 * maintains a list of all LASHJobs, as with this:
 *
 *     static size_t addJob(LASHJobList& joblist, const vector<LASHProcess>& processes, LASHJobState state) {
 *       LASHJob& job = joblist.addJob(state);
 *       for (const LASHProcess& process) job.addProcess(process);
 *       return job.getNum(); // surface the job number the job was assigned
 *     }
 */

#pragma once
#include "lash-process.h"
#include <cstddef>  // for size_t
#include <vector>   // for vector
#include <iostream> // for ostream

/**
 * Enumerated Type: LASHJobState
 * -----------------------------
 * Defines the two states a job might be in at any one time.
 * We only track whether or not a job is running in the foreground
 * or background, not because it needs to be listed, but because it
 * helps us identify which job should respond to forwarded SIGINTs
 * and SIGTSTPs.
 */
enum LASHJobState { kForeground, kBackground };

class LASHJob {

/**
 * Function: operator<<
 * Usage: cout << joblist;
 * -----------------------
 * Inserts a nicely formatted serialization of the provided LASHJob
 * into the provided ostream.
 */
  friend std::ostream& operator<<(std::ostream& os, const LASHJob& job);

public:

/**
 * Constructor: LASHJob
 * --------------------
 * Default constructor, where the job number is just set to 0 (with the understanding
 * that all legitimate job numbers are actually supposed to be positive).
 */
  LASHJob(): num(0) {}

/**
 * Constructor: LASHJob
 * --------------------
 * Constructs an instance of LASHJob with the specified job number and state.
 */
  LASHJob(size_t num, LASHJobState state) : num(num), state(state) {}

/**
 * Method: getNum
 * --------------
 * Retrieves the LASHJob's job number.
 */
  size_t getNum() const { return num; }

/**
 * Method: addProcess
 * ------------------
 * Appends the provided LASHProcess to the sequence of previously appended processes.
 */
  void addProcess(const LASHProcess& process) { processes.push_back(process); }

/**
 * Method: getProcesses
 * --------------------
 * Returns a reference to the sequence of LASHProcess instances making up
 * the job.
 */
  std::vector<LASHProcess>& getProcesses() { return processes; }
  const std::vector<LASHProcess>& getProcesses() const { return processes; }

/**
 * Method: containsProcess
 * -----------------------
 * Returns true if and only if the job contains a process with the specified pid.
 */
  bool containsProcess(pid_t pid) const;

/**
 * Method: getProcess
 * ------------------
 * Returns a reference (or const reference) to the LASHProcess maintained on
 * behalf of the provided process id.  If no such process exists, then
 * a reference to the constant LASHJob::nprocess is returned as a sentinel.
 */
  LASHProcess& getProcess(pid_t pid);
  const LASHProcess& getProcess(pid_t pid) const;

/**
 * Method: getState
 * ----------------
 * Returns the state of the job (which is either kForeground or kBackground).
 */
  LASHJobState getState() const { return state; }

/**
 * Method: setState
 * ----------------
 * Sets the job state (which must be either kForeground or kBackground).
 */
  void setState(LASHJobState state) { this->state = state; }

/**
 * Method: getGroupID
 * ------------------
 * Returns the process group id associated with the job, which should be the pid
 * of the leading process.  If the job is empty, then 0 is returned.
 */
  pid_t getGroupID() const { return processes.empty() ? 0 : processes[0].getID(); }

private:
  size_t num;
  std::vector<LASHProcess> processes;
  LASHJobState state;
  static LASHProcess nprocess;
};
