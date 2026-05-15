/**
 * File: lash.cc
 * -------------
 * Defines the entry point of the lash executable.
 */

#include "lash-parser/lash-parse.h"
#include "lash-parser/lash-readline.h"
#include "lash-parser/lash-parse-exception.h"
#include "lash-signal.h"
#include "lash-job-list.h"
#include "lash-job.h"
#include "lash-process.h"
#include <assert.h>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <string>
#include <algorithm>
#include <fcntl.h>
#include <unistd.h>  // for fork
#include <signal.h>  // for kill
#include <setjmp.h>
#include <sys/wait.h>
#include <errno.h>
#include <termios.h>
using namespace std;

// hand the terminal to pgid. ENOTTY means we don't own the tty (e.g. piped
// stdin), which the assignment says to ignore. anything else is a real bug.
static void giveTerminal(pid_t pgid) {
  if (tcsetpgrp(STDIN_FILENO, pgid) == -1 && errno != ENOTTY) {
    throw LASHException(string("tcsetpgrp: ") + strerror(errno));
  }
}

static LASHJobList joblist; // the one piece of global data we need so signal handlers can access it

/**
 * Function: handleBuiltin
 * -----------------------
 * Examines the leading command of the provided pipeline to see if
 * it's a shell builtin, and if so, handles and executes it.  handleBuiltin
 * returns true if the command is a builtin, and false otherwise.
 */

// small helper - cmd.tokens is NULL terminated, so just walk it
static size_t countTokens(const command& cmd) {
  size_t n = 0;
  while (cmd.tokens[n] != NULL) n++;
  return n;
}

static size_t parseNumber(const char *s, const string& what) {
  if (s == NULL || *s == '\0') throw LASHException(what + ": missing number");
  char *end;
  long v = strtol(s, &end, 10);
  // *end must be '\0' otherwise the string had junk like "3abc"
  if (*end != '\0' || v < 0) throw LASHException(what + ": '" + s + "' is not a valid number");
  return (size_t) v;
}


static LASHProcess& findProcess(const command& cmd, const string& name) {
  size_t n = countTokens(cmd);
  if (n == 1) {
    pid_t pid = (pid_t) parseNumber(cmd.tokens[0], name);
    if (!joblist.containsProcess(pid))
      throw LASHException(name + ": no process with pid " + to_string(pid));
    return joblist.getJobWithProcess(pid).getProcess(pid);
  }
  if (n == 2) {
    size_t jnum = parseNumber(cmd.tokens[0], name);
    size_t pidx = parseNumber(cmd.tokens[1], name);
    if (!joblist.containsJob(jnum))
      throw LASHException(name + ": no such job " + to_string(jnum));
    LASHJob& job = joblist.getJob(jnum);
    if (pidx >= job.getProcesses().size())
      throw LASHException(name + ": job " + to_string(jnum) + " has no process index " + to_string(pidx));
    return job.getProcesses()[pidx];
  }
  throw LASHException(name + ": expects either <pid> or <job> <index>");
}

static void waitForForeground();   // forward decl, defined further down

static void doFg(const command& cmd) {
  if (countTokens(cmd) != 1) throw LASHException("fg: expects exactly one job number");
  size_t num = parseNumber(cmd.tokens[0], "fg");
  if (!joblist.containsJob(num)) throw LASHException("fg: no such job " + to_string(num));

  // block SIGCHLD before we touch the joblist or the wait loop will race
  sigset_t mask, prev;
  sigemptyset(&mask);
  sigaddset(&mask, SIGCHLD);
  sigprocmask(SIG_BLOCK, &mask, &prev);

  LASHJob& job = joblist.getJob(num);
  job.setState(kForeground);
  for (LASHProcess& p : job.getProcesses()) {
    if (p.getState() == kStopped) p.setState(kRunning);
  }
  kill(-job.getGroupID(), SIGCONT);

  giveTerminal(job.getGroupID());
  waitForForeground();
  giveTerminal(getpgrp());
  sigprocmask(SIG_SETMASK, &prev, NULL);
}
static void doBg(const command& cmd) {
  if (countTokens(cmd) != 1) throw LASHException("bg: expects exactly one job number");
  size_t num = parseNumber(cmd.tokens[0], "bg");
  if (!joblist.containsJob(num)) throw LASHException("bg: no such job " + to_string(num));

  LASHJob& job = joblist.getJob(num);
  for (LASHProcess& p : job.getProcesses()) {
    if (p.getState() == kStopped) p.setState(kRunning);
  }
  kill(-job.getGroupID(), SIGCONT);
}

static void doSlay(const command& cmd) {
  LASHProcess& p = findProcess(cmd, "slay");
  kill(p.getID(), SIGKILL);
}

static void doHalt(const command& cmd) {
  LASHProcess& p = findProcess(cmd, "halt");
  if (p.getState() == kStopped) return; // already stopped, nothing to do
  kill(p.getID(), SIGTSTP);
}

static void doCont(const command& cmd) {
  LASHProcess& p = findProcess(cmd, "cont");
  if (p.getState() == kRunning) return;
  kill(p.getID(), SIGCONT);
}


static const string kSupportedBuiltins[] = {"quit", "exit", "fg", "bg", "slay", "halt", "cont", "jobs"};
static const size_t kNumSupportedBuiltins = sizeof(kSupportedBuiltins)/sizeof(kSupportedBuiltins[0]);

static bool handleBuiltin(const pipeline& pipeline) {
  const string& command = pipeline.commands[0].command;
  auto iter = find(kSupportedBuiltins, kSupportedBuiltins + kNumSupportedBuiltins, command);
  if (iter == kSupportedBuiltins + kNumSupportedBuiltins) return false;
  size_t index = iter - kSupportedBuiltins;

  switch (index) {
  case 0:
  case 1: exit(0);
  case 2: doFg(pipeline.commands[0]); break;
  case 3: doBg(pipeline.commands[0]); break;
  case 4: doSlay(pipeline.commands[0]); break;
  case 5: doHalt(pipeline.commands[0]); break;
  case 6: doCont(pipeline.commands[0]); break;
  case 7: cout << joblist; break;
  default: throw LASHException("Internal Error: Builtin command not supported.");
  }

  return true;
}

/**
 * Function: installSignalHandlers
 * -------------------------------
 * Installs user-defined signal handlers for four signals
 * (once you've implemented signal handlers for SIGCHLD,
 * SIGINT, and SIGTSTP, you'll add more installSignalHandler calls) and
 * ignores two others.
 */
static void reapChildren(int sig) {
  // one SIGCHLD can mean several children changed state, so loop with WNOHANG
  while (true) {
    int status;
    pid_t pid = waitpid(-1, &status, WNOHANG | WUNTRACED | WCONTINUED);
    if (pid <= 0) break;

    if (!joblist.containsProcess(pid)) continue;
    LASHJob& job = joblist.getJobWithProcess(pid);
    LASHProcess& proc = job.getProcess(pid);

    if (WIFEXITED(status) || WIFSIGNALED(status)) {
      proc.setState(kTerminated);
    } else if (WIFSTOPPED(status)) {
      proc.setState(kStopped);
    } else if (WIFCONTINUED(status)) {
      proc.setState(kRunning);
    }
    // cout << "[debug] reaped " << pid << endl;
    joblist.synchronize(job);
  }
}

static void forwardToForeground(int sig) {
  if (!joblist.hasForegroundJob()) return;
  pid_t pgid = joblist.getForegroundJob().getGroupID();
  kill(-pgid, sig);  // negative pgid = whole process group
}

static void installSignalHandlers() {
  installSignalHandler(SIGQUIT, [](int sig) { exit(0); });
  installSignalHandler(SIGTTIN, SIG_IGN);
  installSignalHandler(SIGTTOU, SIG_IGN);
  installSignalHandler(SIGCHLD, reapChildren);
  installSignalHandler(SIGINT,  forwardToForeground);
  installSignalHandler(SIGTSTP, forwardToForeground);
}

static void waitForForeground() {
  sigset_t empty;
  sigemptyset(&empty);
  while (joblist.hasForegroundJob()) {
    sigsuspend(&empty);
  }
}

static void createJob(const pipeline& p) {
  const command& cmd = p.commands[0];

  sigset_t mask, prev;
  sigemptyset(&mask);
  sigaddset(&mask, SIGCHLD);
  sigprocmask(SIG_BLOCK, &mask, &prev);

  pid_t pid = fork();
  if (pid < 0) throw LASHException("fork failed");

  if (pid == 0) {
    // child
    setpgid(0, 0);
    sigprocmask(SIG_SETMASK, &prev, NULL);

    // build argv: parser stores program name in cmd.command and only the
    // arguments in cmd.tokens, so we have to glue them back together
    char *argv[kMaxArguments + 2];
    argv[0] = (char *) cmd.command;
    size_t i = 0;
    while (cmd.tokens[i] != NULL) {
      argv[i + 1] = cmd.tokens[i];
      i++;
    }
    argv[i + 1] = NULL;

    execvp(argv[0], argv);
    // only reached if execvp failed
    cerr << "lash: " << argv[0] << ": command not found" << endl;
    exit(1);
  }

  // parent
  setpgid(pid, pid);

  LASHJobState state = p.background ? kBackground : kForeground;
  LASHJob& job = joblist.addJob(state);
  job.addProcess(LASHProcess(pid, cmd));

  if (p.background) {
    cout << "[" << job.getNum() << "] " << pid << endl;
    sigprocmask(SIG_SETMASK, &prev, NULL);
    return;
  }

  giveTerminal(pid);
  waitForForeground();
  // take the terminal back
  if (tcsetpgrp(STDIN_FILENO, getpgrp()) == -1 && errno != ENOTTY) {
    throw LASHException(string("tcsetpgrp: ") + strerror(errno));
  }
  sigprocmask(SIG_SETMASK, &prev, NULL);
}

/**
 * Function: main
 * --------------
 * Defines the entry point for a process running lash.
 * The main function is little more than a read-eval-print
 * loop (i.e. a repl).
 */
int main(int argc, char *argv[]) {
  pid_t lashpid = getpid();
  installSignalHandlers();
  rlinit(argc, argv);
  while (true) {
    string line;
    if (!readline(line)) break;
    if (line.empty()) continue;
    try {
      pipeline p(line);
      bool builtin = handleBuiltin(p);
      if (!builtin) createJob(p);
    } catch (const LASHException& e) {
      cerr << e.what() << endl;
      if (getpid() != lashpid) exit(0); // if exception is thrown from child process, kill it
    }
  }

  return 0;
}
