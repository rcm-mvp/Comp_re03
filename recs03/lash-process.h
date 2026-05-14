/**
 * File: lash-process.h
 * --------------------
 * Defines the behavior of the LASHProcess, which
 * models the state of a single process running under
 * the jurisdiction of lash.  The class is fairly atomic
 * in the sense that it is little more than an
 * object-oriented record that knows how to serialize itself to an ostream.
 *
 * Read through the header comments in lash-job.h and lash-job-list.h to see how
 * the LASHProcess class (by itself, neither difficult nor all that interesting)
 * can be used within LASHJobs and the LASHJobList.
 */

#pragma once
#include "lash-parser/lash-parse.h" // for struct command
#include <vector>   // for vector
#include <string>   // for string
#include <iostream> // for ostream

/**
 * Enumerated Type: LASHProcessState
 * ----------------------------------
 * Defines the various states an individual process might be in at any one time.
 * Processes can be waiting (i.e. we've added it to the job list but haven't formally
 * started it yet), running, stopped (ala SIGTSTP), or terminated (for whatever reason, but
 * is still in the job list because sibling processes in the job list are still running).
 */
enum LASHProcessState {
  kWaiting, kRunning, kStopped, kTerminated
};

class LASHProcess {

/**
 * Function: operator<<
 * Usage: cout << joblist;
 * -----------------------
 * Inserts a nicely formatted serialization of the provided LASHProcess
 * into the provided ostream.
 */
  friend std::ostream& operator<<(std::ostream& os, const LASHProcess& process);

public:

/**
 * Constructor: LASHProcess
 * ------------------------
 * Default constructor, where the process id is set to 0 as a placeholder.
 */
  LASHProcess(): pid(0) {}

/**
 * Constructor: LASHProcess
 * ------------------------
 * Constructs the object to package the provided pid, command line, and process state
 * together.
 */
  LASHProcess(pid_t pid, const command& command, LASHProcessState state = kRunning);

/**
 * Method: getID
 * -------------
 * Returns the pid of the LASHProcess.
 */
  pid_t getID() const { return pid; }

/**
 * Method: getState
 * ----------------
 * Returns the state of the process, which should be one of the
 * legitimate LASHProcessState values.
 */
  LASHProcessState getState() const { return state; }

/**
 * Method: setState
 * ----------------
 * Sets the state of the process to be that provided.
 */
  void setState(LASHProcessState state) { this->state = state; }

private:
  pid_t pid;
  std::vector<std::string> tokens;
  LASHProcessState state;
};
